import { router } from "expo-router";
import { FlatList, Pressable, Text, View } from "react-native";

import { Avatar, Button, EmptyState } from "@/components/ui";
import { localeOf, useT } from "@/lib/i18n";
import { channelDisplayName, parseDate, userDisplayName } from "@/lib/protocol";
import { usePreferences } from "@/store/preferences";
import { useRelay } from "@/store/relay";

export default function NotificationsScreen() {
    const t = useT();
    const language = usePreferences((state) => state.language);
    const me = useRelay((state) => state.user);
    const notifications = useRelay((state) => state.notifications);
    const users = useRelay((state) => state.users);
    const servers = useRelay((state) => state.servers);
    const channels = useRelay((state) => state.channels);
    const clear = useRelay((state) => state.clearNotifications);

    return (
        <View className="flex-1 bg-white dark:bg-slate-900">
            <FlatList
                data={notifications}
                keyExtractor={(notification) => notification.id}
                ListEmptyComponent={<EmptyState>{t("notifications.empty")}</EmptyState>}
                renderItem={({ item }) => {
                    const authorUser = users[item.authorId];
                    const author = authorUser ? userDisplayName(authorUser) : t("common.deletedUser");
                    const channel = channels[item.channelId];
                    return (
                        <Pressable
                            accessibilityRole="button"
                            onPress={() => {
                                router.back();
                                router.push({ pathname: "/chats/[chatId]", params: { chatId: item.channelId } });
                            }}
                            className="flex-row gap-3 px-4 py-3 active:bg-slate-100 dark:active:bg-slate-800"
                        >
                            <Avatar name={author} id={item.authorId} />
                            <View className="flex-1">
                                <Text className="font-semibold text-slate-900 dark:text-slate-100">
                                    {t("notifications.newMessage", { name: author })}
                                </Text>
                                {channel ? (
                                    <Text className="text-xs text-slate-500 dark:text-slate-400">
                                        {channelDisplayName(channel, me?.id, users, servers)} ·{" "}
                                        {parseDate(item.createdAt).toLocaleTimeString(localeOf(language), {
                                            hour: "2-digit",
                                            minute: "2-digit",
                                        })}
                                    </Text>
                                ) : null}
                                <Text numberOfLines={2} className="mt-1 text-slate-700 dark:text-slate-300">
                                    {item.preview}
                                </Text>
                            </View>
                        </Pressable>
                    );
                }}
            />
            {notifications.length > 0 ? (
                <View className="p-4">
                    <Button variant="secondary" title={t("notifications.clear")} onPress={clear} />
                </View>
            ) : null}
        </View>
    );
}
