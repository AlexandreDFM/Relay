import { useMemo } from "react";
import { RefreshControl, SectionList, Text, View } from "react-native";

import { ConnectionBanner } from "@/components/ConnectionBanner";
import { Avatar, EmptyState, SectionTitle } from "@/components/ui";
import { useT } from "@/lib/i18n";
import type { Server, User } from "@/lib/protocol";
import { useRelay } from "@/store/relay";

type Row = { kind: "user"; user: User } | { kind: "server"; server: Server } | { kind: "empty"; text: string };

export default function HomeScreen() {
    const t = useT();
    const me = useRelay((state) => state.user);
    const users = useRelay((state) => state.users);
    const servers = useRelay((state) => state.servers);
    const refresh = useRelay((state) => state.refresh);

    const sections = useMemo(() => {
        const others = Object.values(users)
            .filter((user) => user.id !== me?.id)
            .sort((a, b) => a.name.localeCompare(b.name));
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
                    if (item.kind === "user")
                        return (
                            <View className="flex-row items-center gap-3 px-4 py-2">
                                <Avatar name={item.user.name} id={item.user.id} online={item.user.online} />
                                <Text className="text-base text-slate-900 dark:text-slate-100">{item.user.name}</Text>
                            </View>
                        );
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
