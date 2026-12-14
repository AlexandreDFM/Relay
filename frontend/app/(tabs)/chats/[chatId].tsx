import Ionicons from "@expo/vector-icons/Ionicons";
import { Link, Stack, useFocusEffect, useLocalSearchParams } from "expo-router";
import { useHeaderHeight } from "expo-router/react-navigation";
import { useCallback, useEffect, useMemo, useRef, useState } from "react";
import {
    ActivityIndicator,
    FlatList,
    KeyboardAvoidingView,
    Platform,
    Pressable,
    Text,
    TextInput,
    View,
    type TextInputInstance,
    type TextInputKeyPressEvent,
} from "react-native";

import { ConnectionBanner } from "@/components/ConnectionBanner";
import { useColors } from "@/components/theme";
import { ConfirmDialog, EmptyState } from "@/components/ui";
import { localeOf, useT } from "@/lib/i18n";
import { channelDisplayName, parseDate, type Message, userDisplayName } from "@/lib/protocol";
import { usePreferences } from "@/store/preferences";
import { type OutgoingMessage } from "@/store/reducers";
import { useRelay } from "@/store/relay";

const MAX_LENGTH = 4000;

/** A row of the conversation: a stored message, or one of ours waiting for the server. */
type Row = Message | OutgoingMessage;

function isOutgoing(row: Row): row is OutgoingMessage {
    return "status" in row;
}

export default function ChatScreen() {
    const t = useT();
    const colors = useColors();
    const language = usePreferences((state) => state.language);
    const params = useLocalSearchParams<{ chatId: string }>();
    const channelId = Number(params.chatId);

    const me = useRelay((state) => state.user);
    const channel = useRelay((state) => state.channels[channelId]);
    const users = useRelay((state) => state.users);
    const servers = useRelay((state) => state.servers);
    const messages = useRelay((state) => state.messages[channelId]);
    const outbox = useRelay((state) => state.outbox[channelId]);
    const hasMore = useRelay((state) => state.hasMore[channelId] ?? false);
    const connection = useRelay((state) => state.connection);
    const {
        loadMessages,
        loadOlderMessages,
        sendMessage,
        retryMessage,
        discardMessage,
        editMessage,
        deleteMessage,
        setActiveChannel,
    } = useRelay.getState();

    const [draft, setDraft] = useState("");
    const [editing, setEditing] = useState<Message | null>(null);
    const [selected, setSelected] = useState<Message | null>(null);
    const [deleting, setDeleting] = useState<Message | null>(null);
    const [loadingOlder, setLoadingOlder] = useState(false);
    const [error, setError] = useState<string | null>(null);
    const [sending, setSending] = useState(false);
    const inputRef = useRef<TextInputInstance>(null);
    const headerHeight = useHeaderHeight();

    // Mark the conversation as read while it is on screen.
    useFocusEffect(
        useCallback(() => {
            setActiveChannel(channelId);
            return () => setActiveChannel(null);
        }, [channelId, setActiveChannel]),
    );

    const channelExists = !!channel;
    useEffect(() => {
        if (channelExists && connection === "open") void loadMessages(channelId).catch(() => {});
    }, [channelId, channelExists, connection, loadMessages]);

    const title = channel ? channelDisplayName(channel, me?.id, users, servers) : "";
    const showAuthors = !!channel && (channel.serverId !== null || channel.memberIds.length > 2);
    // Server owners and admins can delete any message of their channels.
    const myRole =
        channel?.serverId != null
            ? servers[channel.serverId]?.members.find((member) => member.userId === me?.id)?.role
            : undefined;
    const moderator = myRole === "owner" || myRole === "admin";
    // Newest first, for the inverted list: messages waiting for the server come last in the conversation.
    const items = useMemo<Row[]>(
        () => [...[...(outbox ?? [])].reverse(), ...[...(messages ?? [])].reverse()],
        [messages, outbox],
    );

    const formatTime = (iso: string) =>
        parseDate(iso).toLocaleTimeString(localeOf(language), { hour: "2-digit", minute: "2-digit" });

    const loadOlder = async () => {
        if (!hasMore || loadingOlder || connection !== "open") return;
        setLoadingOlder(true);
        try {
            await loadOlderMessages(channelId);
        } catch {
            // Retried on the next scroll.
        } finally {
            setLoadingOlder(false);
        }
    };

    const confirmDelete = async () => {
        const message = deleting;
        setDeleting(null);
        if (!message) return;
        try {
            await deleteMessage(channelId, message.id);
            if (editing?.id === message.id) cancelEditing();
        } catch (caught) {
            setError(`${t("chats.actionFailed")} : ${(caught as Error).message}`);
        }
    };

    const startEditing = (message: Message) => {
        setSelected(null);
        setEditing(message);
        setDraft(message.content);
        setError(null);
        inputRef.current?.focus();
    };

    const cancelEditing = () => {
        setEditing(null);
        setDraft("");
    };

    const submit = async () => {
        const content = draft;
        if (!content.trim() || sending) return;
        setError(null);
        if (!editing) {
            // Queued: it shows right away and is sent when the server can be reached.
            sendMessage(channelId, content);
            setDraft("");
            return;
        }
        setSending(true);
        try {
            await editMessage(editing.id, content);
            setDraft("");
            setEditing(null);
        } catch (caught) {
            setError(`${t("chats.sendFailed")} : ${(caught as Error).message}`);
        } finally {
            setSending(false);
        }
    };

    // On the web, Enter sends and Shift+Enter adds a line.
    const onKeyPress = (event: TextInputKeyPressEvent) => {
        const native = event.nativeEvent as TextInputKeyPressEvent["nativeEvent"] & { shiftKey?: boolean };
        if (Platform.OS === "web" && native.key === "Enter" && !native.shiftKey) {
            event.preventDefault();
            void submit();
        } else if (native.key === "Escape" && editing) {
            cancelEditing();
        }
    };

    if (!channel) {
        return (
            <View className="flex-1 bg-white dark:bg-slate-900">
                <Stack.Screen options={{ title: "" }} />
                <EmptyState>{t("chats.unknownChat")}</EmptyState>
            </View>
        );
    }

    return (
        <KeyboardAvoidingView
            className="flex-1 bg-white dark:bg-slate-900"
            // Android 15+ draws edge to edge, so the window no longer shrinks for the keyboard: pad on
            // both platforms. The screen starts below the (opaque) header: shift by its real height.
            behavior="padding"
            keyboardVerticalOffset={headerHeight}
        >
            <Stack.Screen
                options={{
                    title,
                    headerRight:
                        channel.serverId !== null
                            ? () => (
                                  <Link
                                      href={{
                                          pathname: "/servers/[serverId]",
                                          params: { serverId: channel.serverId! },
                                      }}
                                      asChild
                                  >
                                      <Pressable
                                          testID="chat.server-settings"
                                          accessibilityRole="button"
                                          accessibilityLabel={t("servers.settings")}
                                          hitSlop={8}
                                          className="px-2"
                                      >
                                          <Ionicons name="settings-outline" size={22} color={colors.text} />
                                      </Pressable>
                                  </Link>
                              )
                            : undefined,
                }}
            />
            <ConnectionBanner />

            <FlatList
                inverted
                data={items}
                keyExtractor={(row) => (isOutgoing(row) ? `out:${row.clientId}` : String(row.id))}
                // With the keyboard open, a long press on a message must open its actions instead of
                // only closing the keyboard; scrolling the conversation closes it.
                keyboardShouldPersistTaps="handled"
                keyboardDismissMode="on-drag"
                contentContainerClassName="px-3 py-2"
                onEndReached={() => void loadOlder()}
                onEndReachedThreshold={0.3}
                ListFooterComponent={
                    loadingOlder ? (
                        <View className="items-center py-3">
                            <ActivityIndicator accessibilityLabel={t("chats.loadingOlder")} color={colors.tint} />
                        </View>
                    ) : undefined
                }
                ListEmptyComponent={
                    <View style={{ transform: [{ scaleY: -1 }] }}>
                        <EmptyState>{t("chats.noMessages")}</EmptyState>
                    </View>
                }
                renderItem={({ item }) => {
                    if (isOutgoing(item)) {
                        const failed = item.status === "failed";
                        return (
                            <View className="my-1 max-w-[80%] self-end" testID={`chat.outgoing.${item.status}`}>
                                <View
                                    className={`rounded-2xl rounded-br-md px-3 py-2 ${failed ? "bg-red-600" : "bg-brand-500 opacity-60"}`}
                                >
                                    <Text className="text-white">{item.content}</Text>
                                    <Text className="mt-1 text-right text-[10px] text-blue-100">
                                        {failed
                                            ? `${t("chats.sendFailed")}${item.error ? ` : ${item.error}` : ""}`
                                            : t("chats.sending")}
                                    </Text>
                                </View>
                                {failed ? (
                                    <View className="mt-1 flex-row justify-end gap-4">
                                        <Pressable
                                            accessibilityRole="button"
                                            testID="chat.outgoing.retry"
                                            onPress={() => retryMessage(channelId, item.clientId)}
                                            hitSlop={6}
                                        >
                                            <Text className="text-xs font-medium text-brand-500">
                                                {t("chats.retry")}
                                            </Text>
                                        </Pressable>
                                        <Pressable
                                            accessibilityRole="button"
                                            testID="chat.outgoing.discard"
                                            onPress={() => discardMessage(channelId, item.clientId)}
                                            hitSlop={6}
                                        >
                                            <Text className="text-xs font-medium text-red-600">
                                                {t("chats.delete")}
                                            </Text>
                                        </Pressable>
                                    </View>
                                ) : null}
                            </View>
                        );
                    }
                    const mine = item.authorId === me?.id;
                    const canDelete = mine || moderator;
                    return (
                        <View className={`my-1 max-w-[80%] ${mine ? "self-end" : "self-start"}`}>
                            {showAuthors && !mine ? (
                                <Text className="mb-0.5 ml-2 text-xs font-medium text-slate-500 dark:text-slate-400">
                                    {users[item.authorId]
                                        ? userDisplayName(users[item.authorId])
                                        : t("common.deletedUser")}
                                </Text>
                            ) : null}
                            <Pressable
                                disabled={!canDelete}
                                onLongPress={() => setSelected(item)}
                                accessibilityHint={canDelete ? `${t("chats.edit")} / ${t("chats.delete")}` : undefined}
                                className={`rounded-2xl px-3 py-2 ${mine ? "rounded-br-md bg-brand-500" : "rounded-bl-md bg-slate-100 dark:bg-slate-800"} ${editing?.id === item.id || selected?.id === item.id ? "opacity-60" : ""}`}
                            >
                                {/* On iOS and Android, selectable text takes the long press for the system copy
                                    menu: keep it only where the long press opens no action bar. */}
                                <Text
                                    selectable={Platform.OS === "web" || !canDelete}
                                    className={mine ? "text-white" : "text-slate-900 dark:text-slate-100"}
                                >
                                    {item.content}
                                </Text>
                                <View className="mt-1 flex-row items-center justify-end gap-1">
                                    {item.editedAt ? (
                                        <Text
                                            className={`text-[10px] italic ${mine ? "text-blue-100" : "text-slate-400"}`}
                                        >
                                            {t("chats.edited")}
                                        </Text>
                                    ) : null}
                                    <Text className={`text-[10px] ${mine ? "text-blue-100" : "text-slate-400"}`}>
                                        {formatTime(item.createdAt)}
                                    </Text>
                                    {mine && Platform.OS === "web" ? (
                                        <Pressable
                                            accessibilityLabel={t("chats.edit")}
                                            onPress={() => startEditing(item)}
                                            hitSlop={6}
                                        >
                                            <Ionicons name="pencil" size={11} color="#dbeafe" />
                                        </Pressable>
                                    ) : null}
                                    {canDelete && Platform.OS === "web" ? (
                                        <Pressable
                                            accessibilityLabel={t("chats.delete")}
                                            onPress={() => setDeleting(item)}
                                            hitSlop={6}
                                        >
                                            <Ionicons name="trash" size={11} color={mine ? "#dbeafe" : colors.muted} />
                                        </Pressable>
                                    ) : null}
                                </View>
                            </Pressable>
                        </View>
                    );
                }}
            />

            {selected ? (
                <View className="flex-row items-center gap-4 border-t border-slate-200 bg-slate-50 px-4 py-2 dark:border-slate-700 dark:bg-slate-800">
                    {selected.authorId === me?.id ? (
                        <Pressable
                            accessibilityRole="button"
                            testID="chat.action.edit"
                            accessibilityLabel={t("chats.edit")}
                            onPress={() => startEditing(selected)}
                            className="flex-row items-center gap-1"
                        >
                            <Ionicons name="pencil" size={16} color={colors.tint} />
                            <Text className="text-sm text-slate-700 dark:text-slate-200">{t("chats.edit")}</Text>
                        </Pressable>
                    ) : null}
                    <Pressable
                        accessibilityRole="button"
                        testID="chat.action.delete"
                        accessibilityLabel={t("chats.delete")}
                        onPress={() => {
                            setDeleting(selected);
                            setSelected(null);
                        }}
                        className="flex-row items-center gap-1"
                    >
                        <Ionicons name="trash" size={16} color="#dc2626" />
                        <Text className="text-sm text-red-600 dark:text-red-400">{t("chats.delete")}</Text>
                    </Pressable>
                    <View className="flex-1" />
                    <Pressable
                        accessibilityRole="button"
                        accessibilityLabel={t("common.cancel")}
                        onPress={() => setSelected(null)}
                        hitSlop={8}
                    >
                        <Ionicons name="close" size={18} color={colors.muted} />
                    </Pressable>
                </View>
            ) : null}

            <ConfirmDialog
                visible={deleting !== null}
                message={t("chats.deleteConfirm")}
                confirmLabel={t("chats.delete")}
                cancelLabel={t("common.cancel")}
                onConfirm={() => void confirmDelete()}
                onCancel={() => setDeleting(null)}
            />

            {editing ? (
                <View className="flex-row items-center border-t border-slate-200 bg-slate-50 px-4 py-2 dark:border-slate-700 dark:bg-slate-800">
                    <Ionicons name="pencil" size={14} color={colors.tint} />
                    <Text className="ml-2 flex-1 text-sm text-slate-600 dark:text-slate-300">{t("chats.editing")}</Text>
                    <Pressable
                        accessibilityRole="button"
                        accessibilityLabel={t("common.cancel")}
                        onPress={cancelEditing}
                        hitSlop={8}
                    >
                        <Ionicons name="close" size={18} color={colors.muted} />
                    </Pressable>
                </View>
            ) : null}

            {error ? (
                <Text accessibilityRole="alert" className="px-4 pt-2 text-sm text-red-600 dark:text-red-400">
                    {error}
                </Text>
            ) : null}

            <View className="flex-row items-end gap-2 border-t border-slate-200 p-3 dark:border-slate-700">
                <TextInput
                    ref={inputRef}
                    value={draft}
                    onChangeText={setDraft}
                    onKeyPress={onKeyPress}
                    placeholder={t("chats.placeholder")}
                    placeholderTextColor={colors.muted}
                    testID="chat.input"
                    // iOS already reads the placeholder: a label equal to it would be read twice.
                    accessibilityLabel={Platform.OS === "ios" ? undefined : t("chats.placeholder")}
                    multiline
                    maxLength={MAX_LENGTH}
                    className="max-h-32 min-h-11 flex-1 rounded-2xl border border-slate-300 bg-white px-4 py-2.5 text-base text-slate-900 dark:border-slate-600 dark:bg-slate-800 dark:text-slate-100"
                />
                <Pressable
                    accessibilityRole="button"
                    testID="chat.send"
                    accessibilityLabel={editing ? t("common.save") : t("chats.send")}
                    disabled={!draft.trim() || sending}
                    onPress={() => void submit()}
                    className={`h-11 w-11 items-center justify-center rounded-full bg-brand-500 ${!draft.trim() || sending ? "opacity-40" : ""}`}
                >
                    <Ionicons name={editing ? "checkmark" : "send"} size={20} color="#fff" />
                </Pressable>
            </View>
        </KeyboardAvoidingView>
    );
}
