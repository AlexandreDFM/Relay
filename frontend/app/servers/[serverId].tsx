import { router, Stack, useLocalSearchParams } from "expo-router";
import { useMemo, useState } from "react";
import { useHeaderHeight } from "expo-router/react-navigation";
import { KeyboardAvoidingView, Pressable, ScrollView, Share, Text, View } from "react-native";

import { ConnectionBanner } from "@/components/ConnectionBanner";
import { Avatar, Button, ConfirmDialog, EmptyState, SectionTitle, TextField } from "@/components/ui";
import { useT } from "@/lib/i18n";
import { RelayError, type Channel, type Member, userDisplayName } from "@/lib/protocol";
import { useRelay } from "@/store/relay";

/** A confirmation waiting for the user, and what to do once confirmed. */
interface Pending {
    message: string;
    confirmLabel: string;
    action: () => Promise<void>;
}

export default function ServerScreen() {
    const t = useT();
    const headerHeight = useHeaderHeight();
    const params = useLocalSearchParams<{ serverId: string }>();
    const serverId = Number(params.serverId);

    const me = useRelay((state) => state.user);
    const server = useRelay((state) => state.servers[serverId]);
    const users = useRelay((state) => state.users);
    const allChannels = useRelay((state) => state.channels);
    const { createInvite, createChannel, deleteChannel, deleteServer, leaveServer, removeMember, setRole } =
        useRelay.getState();

    const [invite, setInvite] = useState<string | null>(null);
    const [channelName, setChannelName] = useState("");
    const [pending, setPending] = useState<Pending | null>(null);
    const [error, setError] = useState<string | null>(null);
    const [busy, setBusy] = useState(false);

    const channels = useMemo(
        () =>
            Object.values(allChannels)
                .filter((channel) => channel.serverId === serverId)
                .sort((a, b) => a.position - b.position || a.id - b.id),
        [allChannels, serverId],
    );
    const myRole = server?.members.find((member) => member.userId === me?.id)?.role;
    const isOwner = myRole === "owner";
    const canManage = isOwner || myRole === "admin";

    const run = async (action: () => Promise<void>) => {
        setBusy(true);
        setError(null);
        try {
            await action();
        } catch (caught) {
            const forbidden = caught instanceof RelayError && caught.code === "FORBIDDEN";
            setError(forbidden ? t("servers.forbidden") : `${t("servers.failed")} : ${(caught as Error).message}`);
        } finally {
            setBusy(false);
        }
    };

    if (!server) {
        return (
            <View className="flex-1 bg-white dark:bg-slate-900">
                <Stack.Screen options={{ title: "" }} />
                <EmptyState>{t("servers.notFound")}</EmptyState>
            </View>
        );
    }

    const nameOf = (userId: number) => {
        const user = users[userId];
        return user ? userDisplayName(user) : `#${userId}`;
    };
    const roleLabel = (member: Member) => t(`servers.${member.role}`);
    // The owner manages everyone else; an admin manages plain members.
    const canRemove = (member: Member) =>
        member.userId !== me?.id && (isOwner || (myRole === "admin" && member.role === "member"));

    /** Leaving or deleting: back to the conversations, whose server channels are gone. */
    const leave = async (action: () => Promise<void>) => {
        await action();
        router.dismissTo("/chats");
    };

    const askDeleteChannel = (channel: Channel) =>
        setPending({
            message: t("servers.deleteChannelConfirm", { name: channel.name }),
            confirmLabel: t("chats.delete"),
            action: () => deleteChannel(channel),
        });

    const members = [...server.members].sort(
        (a, b) =>
            ["owner", "admin", "member"].indexOf(a.role) - ["owner", "admin", "member"].indexOf(b.role) ||
            nameOf(a.userId).localeCompare(nameOf(b.userId)),
    );

    return (
        // Pads for the keyboard on both platforms: Android 15+ no longer shrinks the window for it.
        <KeyboardAvoidingView
            className="flex-1 bg-white dark:bg-slate-900"
            behavior="padding"
            keyboardVerticalOffset={headerHeight}
        >
            <Stack.Screen options={{ title: server.name }} />
            <ConnectionBanner />
            <ScrollView contentContainerClassName="pb-10" keyboardShouldPersistTaps="handled">
                <SectionTitle>{t("servers.inviteTitle")}</SectionTitle>
                <View className="mx-4 gap-3">
                    {invite ? (
                        <View className="flex-row items-center rounded-xl bg-slate-100 p-4 dark:bg-slate-800">
                            <Text
                                selectable
                                testID="servers.invite-code"
                                className="flex-1 text-slate-900 dark:text-slate-100"
                            >
                                {t("servers.inviteCode", { code: invite })}
                            </Text>
                            <Pressable
                                accessibilityRole="button"
                                onPress={() =>
                                    void Share.share({
                                        message: t("servers.shareMessage", { name: server.name, code: invite }),
                                    })
                                }
                                hitSlop={6}
                            >
                                <Text className="font-medium text-brand-500">{t("servers.share")}</Text>
                            </Pressable>
                        </View>
                    ) : (
                        <Button
                            testID="servers.create-invite"
                            variant="secondary"
                            title={t("servers.createInvite")}
                            disabled={busy}
                            onPress={() => void run(async () => setInvite((await createInvite(serverId)).code))}
                        />
                    )}
                </View>

                <SectionTitle>{t("servers.channels")}</SectionTitle>
                <View className="mx-4 overflow-hidden rounded-xl bg-slate-100 dark:bg-slate-800">
                    {channels.map((channel, index) => (
                        <View
                            key={channel.id}
                            className={`flex-row items-center px-4 py-3 ${index > 0 ? "border-t border-slate-200 dark:border-slate-700" : ""}`}
                        >
                            <Text className="flex-1 text-slate-900 dark:text-slate-100">#{channel.name}</Text>
                            {canManage ? (
                                <Pressable
                                    accessibilityRole="button"
                                    accessibilityLabel={`${t("chats.delete")} #${channel.name}`}
                                    onPress={() => askDeleteChannel(channel)}
                                    hitSlop={6}
                                >
                                    <Text className="text-sm font-medium text-red-600 dark:text-red-400">
                                        {t("chats.delete")}
                                    </Text>
                                </Pressable>
                            ) : null}
                        </View>
                    ))}
                </View>
                {canManage ? (
                    <View className="mx-4 mt-3 flex-row items-end gap-3">
                        <TextField
                            testID="servers.channel-name"
                            className="flex-1"
                            label={t("servers.channelName")}
                            value={channelName}
                            onChangeText={setChannelName}
                            maxLength={64}
                            autoCapitalize="none"
                        />
                        <Button
                            testID="servers.add-channel"
                            title={t("servers.addChannel")}
                            disabled={!channelName.trim() || busy}
                            onPress={() =>
                                void run(async () => {
                                    await createChannel(serverId, channelName.trim());
                                    setChannelName("");
                                })
                            }
                        />
                    </View>
                ) : null}

                <SectionTitle>{t("servers.members")}</SectionTitle>
                <View className="mx-4 overflow-hidden rounded-xl bg-slate-100 dark:bg-slate-800">
                    {members.map((member, index) => (
                        <View
                            key={member.userId}
                            testID={`servers.member.${users[member.userId]?.name ?? member.userId}`}
                            className={`flex-row items-center gap-3 px-4 py-3 ${index > 0 ? "border-t border-slate-200 dark:border-slate-700" : ""}`}
                        >
                            <Avatar
                                name={nameOf(member.userId)}
                                id={member.userId}
                                uri={users[member.userId]?.avatar}
                                online={users[member.userId]?.online}
                                size="sm"
                            />
                            <View className="flex-1">
                                <Text className="text-slate-900 dark:text-slate-100">
                                    {member.userId === me?.id ? t("common.you") : nameOf(member.userId)}
                                </Text>
                                <Text className="text-xs text-slate-500 dark:text-slate-400">{roleLabel(member)}</Text>
                            </View>
                            {isOwner && member.role !== "owner" ? (
                                <Pressable
                                    accessibilityRole="button"
                                    testID={`servers.toggle-admin.${nameOf(member.userId)}`}
                                    onPress={() =>
                                        void run(() =>
                                            setRole(
                                                serverId,
                                                member.userId,
                                                member.role === "admin" ? "member" : "admin",
                                            ),
                                        )
                                    }
                                    hitSlop={6}
                                >
                                    <Text className="text-sm font-medium text-brand-500">
                                        {member.role === "admin" ? t("servers.removeAdmin") : t("servers.makeAdmin")}
                                    </Text>
                                </Pressable>
                            ) : null}
                            {canRemove(member) ? (
                                <Pressable
                                    accessibilityRole="button"
                                    testID={`servers.remove-member.${nameOf(member.userId)}`}
                                    onPress={() =>
                                        setPending({
                                            message: t("servers.removeConfirm", { name: nameOf(member.userId) }),
                                            confirmLabel: t("servers.remove"),
                                            action: () => removeMember(serverId, member.userId),
                                        })
                                    }
                                    hitSlop={6}
                                >
                                    <Text className="text-sm font-medium text-red-600 dark:text-red-400">
                                        {t("servers.remove")}
                                    </Text>
                                </Pressable>
                            ) : null}
                        </View>
                    ))}
                </View>

                <View className="mx-4 mt-8">
                    {isOwner ? (
                        <Button
                            testID="servers.delete"
                            variant="danger"
                            title={t("servers.delete")}
                            disabled={busy}
                            onPress={() =>
                                setPending({
                                    message: t("servers.deleteConfirm", { name: server.name }),
                                    confirmLabel: t("servers.delete"),
                                    action: () => leave(() => deleteServer(serverId)),
                                })
                            }
                        />
                    ) : (
                        <Button
                            testID="servers.leave"
                            variant="danger"
                            title={t("servers.leave")}
                            disabled={busy}
                            onPress={() =>
                                setPending({
                                    message: t("servers.leaveConfirm", { name: server.name }),
                                    confirmLabel: t("servers.leave"),
                                    action: () => leave(() => leaveServer(serverId)),
                                })
                            }
                        />
                    )}
                </View>

                {error ? (
                    <Text accessibilityRole="alert" className="mx-4 mt-4 text-sm text-red-600 dark:text-red-400">
                        {error}
                    </Text>
                ) : null}
            </ScrollView>

            <ConfirmDialog
                visible={pending !== null}
                message={pending?.message ?? ""}
                confirmLabel={pending?.confirmLabel ?? ""}
                cancelLabel={t("common.cancel")}
                onCancel={() => setPending(null)}
                onConfirm={() => {
                    const action = pending?.action;
                    setPending(null);
                    if (action) void run(action);
                }}
            />
        </KeyboardAvoidingView>
    );
}
