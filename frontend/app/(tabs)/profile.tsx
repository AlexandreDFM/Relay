import { useHeaderHeight } from "expo-router/react-navigation";
import { useState } from "react";
import { KeyboardAvoidingView, Pressable, ScrollView, Text, View } from "react-native";

import { ConnectionBanner } from "@/components/ConnectionBanner";
import { Avatar, Button, SectionTitle, TextField } from "@/components/ui";
import { AvatarTooLargeError, pickAvatar } from "@/lib/avatar";
import { useT, type TranslationKey } from "@/lib/i18n";
import { RelayError, userDisplayName, type ProfileChange } from "@/lib/protocol";
import { useRelay } from "@/store/relay";

/** Same limits as the server. */
const MAX_DISPLAY_NAME = 32;
const MAX_STATUS = 128;

function errorKey(error: unknown): TranslationKey {
    if (error instanceof AvatarTooLargeError) return "profile.photoTooLarge";
    if (error instanceof RelayError && error.code === "RATE_LIMITED") return "auth.rateLimited";
    if (error instanceof RelayError && error.code === "BAD_REQUEST") return "profile.invalid";
    return "account.failed";
}

export default function ProfileScreen() {
    const t = useT();
    const headerHeight = useHeaderHeight();
    const user = useRelay((state) => state.user);
    const updateProfile = useRelay((state) => state.updateProfile);
    const connection = useRelay((state) => state.connection);
    const serverCount = useRelay((state) => Object.keys(state.servers).length);
    const chatCount = useRelay((state) => Object.keys(state.channels).length);
    const online = connection === "open";

    const savedName = user?.displayName ?? "";
    const savedStatus = user?.statusText ?? "";
    // Drafts: null until edited, so that a change made on another device shows here.
    const [nameDraft, setDisplayName] = useState<string | null>(null);
    const [statusDraft, setStatus] = useState<string | null>(null);
    const displayName = nameDraft ?? savedName;
    const status = statusDraft ?? savedStatus;
    const [busy, setBusy] = useState<"fields" | "photo" | null>(null);
    const [message, setMessage] = useState<{ text: string; success?: boolean } | null>(null);

    const changed = displayName.trim() !== savedName || status.trim() !== savedStatus;

    const save = async (change: ProfileChange, kind: "fields" | "photo", done?: TranslationKey) => {
        setBusy(kind);
        setMessage(null);
        try {
            await updateProfile(change);
            if (kind === "fields") {
                setDisplayName(null);
                setStatus(null);
            }
            if (done) setMessage({ text: t(done), success: true });
        } catch (error) {
            setMessage({ text: t(errorKey(error)) });
        } finally {
            setBusy(null);
        }
    };

    const choosePhoto = async () => {
        setMessage(null);
        try {
            const avatar = await pickAvatar();
            if (avatar) await save({ avatar }, "photo");
        } catch (error) {
            setMessage({ text: t(errorKey(error)) });
        }
    };

    if (!user) return null;
    const shownName = userDisplayName(user);
    const locked = busy !== null || !online;

    return (
        <KeyboardAvoidingView
            className="flex-1 bg-white dark:bg-slate-900"
            behavior="padding"
            keyboardVerticalOffset={headerHeight}
        >
            <ConnectionBanner />
            <ScrollView contentContainerClassName="items-center p-8" keyboardShouldPersistTaps="handled">
                <Pressable
                    testID="profile.photo"
                    accessibilityRole="button"
                    accessibilityLabel={t("profile.changePhoto")}
                    disabled={locked}
                    onPress={() => void choosePhoto()}
                    className={busy === "photo" ? "opacity-50" : ""}
                >
                    <Avatar name={shownName} id={user.id} uri={user.avatar} size="lg" />
                </Pressable>
                <View className="mt-2 flex-row gap-4">
                    <Pressable disabled={locked} onPress={() => void choosePhoto()} hitSlop={6}>
                        <Text className="text-sm font-medium text-brand-500">{t("profile.changePhoto")}</Text>
                    </Pressable>
                    {user.avatar ? (
                        <Pressable
                            testID="profile.removePhoto"
                            disabled={locked}
                            onPress={() => void save({ avatar: null }, "photo")}
                            hitSlop={6}
                        >
                            <Text className="text-sm font-medium text-red-600">{t("profile.removePhoto")}</Text>
                        </Pressable>
                    ) : null}
                </View>

                <Text className="mt-4 text-2xl font-bold text-slate-900 dark:text-slate-100">{shownName}</Text>
                {user.displayName ? <Text className="text-slate-500 dark:text-slate-400">@{user.name}</Text> : null}
                {user.statusText ? (
                    <Text className="mt-1 text-center text-slate-600 dark:text-slate-300">{user.statusText}</Text>
                ) : null}
                <View className="mt-2 flex-row items-center gap-2">
                    <View className={`h-2.5 w-2.5 rounded-full ${online ? "bg-emerald-500" : "bg-slate-400"}`} />
                    <Text className="text-slate-500 dark:text-slate-400">
                        {online ? t("profile.online") : t("profile.offline")}
                    </Text>
                </View>

                <View className="mt-8 w-full max-w-sm flex-row gap-3">
                    <Stat label={t("profile.servers")} value={serverCount} />
                    <Stat label={t("profile.chats")} value={chatCount} />
                </View>

                <View className="mt-4 w-full max-w-sm">
                    <SectionTitle>{t("profile.editTitle")}</SectionTitle>
                    <View className="gap-3 px-4">
                        <TextField
                            testID="profile.displayName"
                            label={t("profile.displayName")}
                            placeholder={user.name}
                            value={displayName}
                            onChangeText={setDisplayName}
                            maxLength={MAX_DISPLAY_NAME}
                            autoCapitalize="words"
                            autoComplete="name"
                            textContentType="nickname"
                        />
                        <TextField
                            testID="profile.status"
                            label={t("profile.status")}
                            placeholder={t("profile.statusPlaceholder")}
                            value={status}
                            onChangeText={setStatus}
                            maxLength={MAX_STATUS}
                        />
                        <Button
                            testID="profile.save"
                            title={t("profile.save")}
                            loading={busy === "fields"}
                            disabled={!changed || locked}
                            onPress={() =>
                                void save(
                                    { displayName: displayName.trim() || null, statusText: status.trim() || null },
                                    "fields",
                                    "profile.saved",
                                )
                            }
                        />
                    </View>
                    {message ? (
                        <Text
                            accessibilityRole="alert"
                            className={`mx-4 mt-2 text-sm ${message.success ? "text-emerald-600 dark:text-emerald-400" : "text-red-600 dark:text-red-400"}`}
                        >
                            {message.text}
                        </Text>
                    ) : null}
                </View>
            </ScrollView>
        </KeyboardAvoidingView>
    );
}

function Stat({ label, value }: { label: string; value: number }) {
    return (
        <View className="flex-1 items-center rounded-2xl bg-slate-100 p-4 dark:bg-slate-800">
            <Text className="text-2xl font-bold text-slate-900 dark:text-slate-100">{value}</Text>
            <Text className="text-sm text-slate-500 dark:text-slate-400">{label}</Text>
        </View>
    );
}
