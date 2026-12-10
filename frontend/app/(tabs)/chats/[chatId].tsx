import Ionicons from "@expo/vector-icons/Ionicons";
import { Stack, useFocusEffect, useLocalSearchParams } from "expo-router";
import { useCallback, useEffect, useMemo, useRef, useState } from "react";
import {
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
import { EmptyState } from "@/components/ui";
import { localeOf, useT } from "@/lib/i18n";
import { chatDisplayName, NO_SERVER, parseDate, type Message } from "@/lib/protocol";
import { usePreferences } from "@/store/preferences";
import { useRelay } from "@/store/relay";

const MAX_LENGTH = 4000;

export default function ChatScreen() {
    const t = useT();
    const colors = useColors();
    const language = usePreferences((state) => state.language);
    const params = useLocalSearchParams<{ chatId: string }>();
    const chatId = Number(params.chatId);

    const me = useRelay((state) => state.user);
    const chat = useRelay((state) => state.chats[chatId]);
    const users = useRelay((state) => state.users);
    const servers = useRelay((state) => state.servers);
    const messages = useRelay((state) => state.messages[chatId]);
    const connection = useRelay((state) => state.connection);
    const { loadMessages, sendMessage, editMessage, setActiveChat } = useRelay.getState();

    const [draft, setDraft] = useState("");
    const [editing, setEditing] = useState<Message | null>(null);
    const [error, setError] = useState<string | null>(null);
    const [sending, setSending] = useState(false);
    const inputRef = useRef<TextInputInstance>(null);

    // Mark the conversation as read while it is on screen.
    useFocusEffect(
        useCallback(() => {
            setActiveChat(chatId);
            return () => setActiveChat(null);
        }, [chatId, setActiveChat]),
    );

    const chatExists = !!chat;
    useEffect(() => {
        if (chatExists && connection === "open") void loadMessages(chatId).catch(() => {});
    }, [chatId, chatExists, connection, loadMessages]);

    const title = chat ? chatDisplayName(chat, me?.id, users, servers) : "";
    const showAuthors = !!chat && (chat.serverId !== NO_SERVER || chat.members.length > 2);
    // Newest first, for the inverted list.
    const items = useMemo(() => [...(messages ?? [])].reverse(), [messages]);

    const formatTime = (iso: string) =>
        parseDate(iso).toLocaleTimeString(localeOf(language), { hour: "2-digit", minute: "2-digit" });

    const startEditing = (message: Message) => {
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
        setSending(true);
        setError(null);
        try {
            if (editing) await editMessage(chatId, editing.id, content);
            else await sendMessage(chatId, content);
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

    if (!chat) {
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
            behavior={Platform.OS === "ios" ? "padding" : undefined}
            keyboardVerticalOffset={Platform.OS === "ios" ? 90 : 0}
        >
            <Stack.Screen options={{ title }} />
            <ConnectionBanner />

            <FlatList
                inverted
                data={items}
                keyExtractor={(message) => String(message.id)}
                contentContainerClassName="px-3 py-2"
                ListEmptyComponent={
                    <View style={{ transform: [{ scaleY: -1 }] }}>
                        <EmptyState>{t("chats.noMessages")}</EmptyState>
                    </View>
                }
                renderItem={({ item }) => {
                    const mine = item.authorId === me?.id;
                    return (
                        <View className={`my-1 max-w-[80%] ${mine ? "self-end" : "self-start"}`}>
                            {showAuthors && !mine ? (
                                <Text className="mb-0.5 ml-2 text-xs font-medium text-slate-500 dark:text-slate-400">
                                    {users[item.authorId]?.name ?? `#${item.authorId}`}
                                </Text>
                            ) : null}
                            <Pressable
                                disabled={!mine}
                                onLongPress={() => startEditing(item)}
                                accessibilityHint={mine ? t("chats.edit") : undefined}
                                className={`rounded-2xl px-3 py-2 ${mine ? "rounded-br-md bg-brand-500" : "rounded-bl-md bg-slate-100 dark:bg-slate-800"} ${editing?.id === item.id ? "opacity-60" : ""}`}
                            >
                                <Text selectable className={mine ? "text-white" : "text-slate-900 dark:text-slate-100"}>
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
                                </View>
                            </Pressable>
                        </View>
                    );
                }}
            />

            {editing ? (
                <View className="flex-row items-center border-t border-slate-200 bg-slate-50 px-4 py-2 dark:border-slate-700 dark:bg-slate-800">
                    <Ionicons name="pencil" size={14} color={colors.tint} />
                    <Text className="ml-2 flex-1 text-sm text-slate-600 dark:text-slate-300">{t("chats.editing")}</Text>
                    <Pressable accessibilityLabel={t("common.cancel")} onPress={cancelEditing} hitSlop={8}>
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
                    accessibilityLabel={t("chats.placeholder")}
                    multiline
                    maxLength={MAX_LENGTH}
                    className="max-h-32 min-h-11 flex-1 rounded-2xl border border-slate-300 bg-white px-4 py-2.5 text-base text-slate-900 dark:border-slate-600 dark:bg-slate-800 dark:text-slate-100"
                />
                <Pressable
                    accessibilityRole="button"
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
