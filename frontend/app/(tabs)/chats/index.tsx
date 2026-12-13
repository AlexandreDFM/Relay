import { router, useFocusEffect } from "expo-router";
import { useCallback, useMemo } from "react";
import { FlatList, Pressable, RefreshControl, Text, View } from "react-native";

import { ConnectionBanner } from "@/components/ConnectionBanner";
import { Avatar, Badge, EmptyState } from "@/components/ui";
import { localeOf, useT } from "@/lib/i18n";
import { channelDisplayName, parseDate, type Channel, type Message, userDisplayName } from "@/lib/protocol";
import { usePreferences } from "@/store/preferences";
import { useRelay } from "@/store/relay";

interface Row {
    channel: Channel;
    name: string;
    last?: Message;
    unread: number;
}

export default function ChatsScreen() {
    const t = useT();
    const language = usePreferences((state) => state.language);
    const me = useRelay((state) => state.user);
    const users = useRelay((state) => state.users);
    const servers = useRelay((state) => state.servers);
    const channels = useRelay((state) => state.channels);
    const messages = useRelay((state) => state.messages);
    const unread = useRelay((state) => state.unread);
    const connection = useRelay((state) => state.connection);
    const refresh = useRelay((state) => state.refresh);
    const loadMessages = useRelay((state) => state.loadMessages);

    // Load the history of conversations not opened yet, for the previews.
    useFocusEffect(
        useCallback(() => {
            if (connection !== "open") return;
            const loaded = useRelay.getState().messages;
            for (const id of Object.keys(channels).map(Number)) if (!loaded[id]) void loadMessages(id).catch(() => {});
        }, [connection, channels, loadMessages]),
    );

    const rows = useMemo<Row[]>(() => {
        return Object.values(channels)
            .map((channel) => ({
                channel,
                name: channelDisplayName(channel, me?.id, users, servers),
                last: messages[channel.id]?.at(-1),
                unread: unread[channel.id] ?? 0,
            }))
            .sort((a, b) => {
                const at = a.last ? parseDate(a.last.createdAt).getTime() : 0;
                const bt = b.last ? parseDate(b.last.createdAt).getTime() : 0;
                return bt - at || b.channel.id - a.channel.id;
            });
    }, [channels, messages, unread, me?.id, users, servers]);

    const formatTime = (iso: string) => {
        const date = parseDate(iso);
        const sameDay = date.toDateString() === new Date().toDateString();
        return date.toLocaleString(
            localeOf(language),
            sameDay ? { hour: "2-digit", minute: "2-digit" } : { day: "2-digit", month: "2-digit" },
        );
    };

    return (
        <View className="flex-1 bg-white dark:bg-slate-900">
            <ConnectionBanner />
            <FlatList
                data={rows}
                keyExtractor={(row) => String(row.channel.id)}
                refreshControl={<RefreshControl refreshing={false} onRefresh={() => void refresh().catch(() => {})} />}
                ListEmptyComponent={<EmptyState>{t("chats.empty")}</EmptyState>}
                ItemSeparatorComponent={() => <View className="ml-[72px] h-px bg-slate-200 dark:bg-slate-800" />}
                renderItem={({ item }) => {
                    const author =
                        item.last &&
                        (item.last.authorId === me?.id
                            ? t("common.you")
                            : users[item.last.authorId] && userDisplayName(users[item.last.authorId]));
                    return (
                        <Pressable
                            accessibilityRole="button"
                            accessibilityLabel={item.name}
                            onPress={() =>
                                router.push({ pathname: "/chats/[chatId]", params: { chatId: item.channel.id } })
                            }
                            className="flex-row items-center gap-3 px-4 py-3 active:bg-slate-100 dark:active:bg-slate-800"
                        >
                            <Avatar name={item.name} id={item.channel.id} />
                            <View className="flex-1">
                                <View className="flex-row items-center">
                                    <Text
                                        numberOfLines={1}
                                        className={`flex-1 text-base text-slate-900 dark:text-slate-100 ${item.unread ? "font-bold" : "font-medium"}`}
                                    >
                                        {item.name}
                                    </Text>
                                    {item.last ? (
                                        <Text className="ml-2 text-xs text-slate-400">
                                            {formatTime(item.last.createdAt)}
                                        </Text>
                                    ) : null}
                                </View>
                                <View className="mt-0.5 flex-row items-center">
                                    <Text
                                        numberOfLines={1}
                                        className="flex-1 text-sm text-slate-500 dark:text-slate-400"
                                    >
                                        {item.last
                                            ? `${author ? `${author} : ` : ""}${item.last.content}`
                                            : t("chats.noMessages")}
                                    </Text>
                                    <Badge count={item.unread} />
                                </View>
                            </View>
                        </Pressable>
                    );
                }}
            />
        </View>
    );
}
