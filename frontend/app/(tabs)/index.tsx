import { router } from "expo-router";
import { useMemo, useState } from "react";
import { Pressable, RefreshControl, SectionList, Text, View } from "react-native";

import { ConnectionBanner } from "@/components/ConnectionBanner";
import { Avatar, EmptyState, SectionTitle } from "@/components/ui";
import { useT } from "@/lib/i18n";
import type { Server, User } from "@/lib/protocol";
import { useRelay } from "@/store/relay";
import { userDisplayName } from "@/lib/protocol";

type Row = { kind: "user"; user: User } | { kind: "server"; server: Server } | { kind: "empty"; text: string };

export default function HomeScreen() {
    const t = useT();
    const me = useRelay((state) => state.user);
    const users = useRelay((state) => state.users);
    const servers = useRelay((state) => state.servers);
    const refresh = useRelay((state) => state.refresh);
    const openDirectMessage = useRelay((state) => state.openDirectMessage);
    const [error, setError] = useState<string | null>(null);

    const openConversation = async (user: User) => {
        setError(null);
        try {
            const channel = await openDirectMessage(user.id);
            router.push({ pathname: "/chats/[chatId]", params: { chatId: channel.id } });
        } catch (caught) {
            setError(`${t("chats.actionFailed")} : ${(caught as Error).message}`);
        }
    };

    const sections = useMemo(() => {
        const others = Object.values(users)
            .filter((user) => user.id !== me?.id)
            .sort((a, b) => userDisplayName(a).localeCompare(userDisplayName(b)));
        const online = others.filter((user) => user.online);
        const offline = others.filter((user) => !user.online);
        const serverList = Object.values(servers).sort((a, b) => a.name.localeCompare(b.name));

        const rows = (items: Row[], emptyText: string): Row[] =>
            items.length > 0 ? items : [{ kind: "empty", text: emptyText }];

        return [
            {
                title: `${t("home.online")} · ${online.length}`,
                data: rows(
                    online.map((user) => ({ kind: "user", user })),
                    t("home.nobody"),
                ),
            },
            {
                title: t("home.servers"),
                data: rows(
                    serverList.map((server) => ({ kind: "server", server })),
                    t("home.noServers"),
                ),
            },
            {
                title: `${t("home.offline")} · ${offline.length}`,
                data: rows(
                    offline.map((user) => ({ kind: "user", user })),
                    t("home.nobody"),
                ),
            },
        ];
    }, [users, servers, me?.id, t]);

    return (
        <View className="flex-1 bg-white dark:bg-slate-900">
            <ConnectionBanner />
            {error ? (
                <Text accessibilityRole="alert" className="px-4 pt-2 text-sm text-red-600 dark:text-red-400">
                    {error}
                </Text>
            ) : null}
            <SectionList<Row>
                sections={sections}
                keyExtractor={(row, index) =>
                    row.kind === "user" ? `u${row.user.id}` : row.kind === "server" ? `s${row.server.id}` : `e${index}`
                }
                renderSectionHeader={({ section }) => <SectionTitle>{section.title}</SectionTitle>}
                refreshControl={<RefreshControl refreshing={false} onRefresh={() => void refresh().catch(() => {})} />}
                stickySectionHeadersEnabled={false}
                contentContainerClassName="pb-8"
                renderItem={({ item }) => {
                    if (item.kind === "empty") return <EmptyState>{item.text}</EmptyState>;
                    if (item.kind === "user") {
                        const user = item.user;
                        return (
                            <Pressable
                                accessibilityRole="button"
                                accessibilityLabel={t("home.message", { name: userDisplayName(user) })}
                                onPress={() => void openConversation(user)}
                                className="flex-row items-center gap-3 px-4 py-2 active:bg-slate-100 dark:active:bg-slate-800"
                            >
                                <Avatar
                                    name={userDisplayName(user)}
                                    id={user.id}
                                    uri={user.avatar}
                                    online={user.online}
                                />
                                <View className="flex-1">
                                    <Text className="text-base text-slate-900 dark:text-slate-100">
                                        {userDisplayName(user)}
                                    </Text>
                                    {user.statusText ? (
                                        <Text numberOfLines={1} className="text-sm text-slate-500 dark:text-slate-400">
                                            {user.statusText}
                                        </Text>
                                    ) : null}
                                </View>
                            </Pressable>
                        );
                    }
                    return (
                        <View className="flex-row items-center gap-3 px-4 py-2">
                            <Avatar name={item.server.name} id={item.server.id + 3} />
                            <View className="flex-1">
                                <Text className="text-base font-medium text-slate-900 dark:text-slate-100">
                                    {item.server.name}
                                </Text>
                                <Text className="text-sm text-slate-500 dark:text-slate-400">
                                    {t("home.members", { count: item.server.members.length })}
                                </Text>
                            </View>
                        </View>
                    );
                }}
            />
        </View>
    );
}
