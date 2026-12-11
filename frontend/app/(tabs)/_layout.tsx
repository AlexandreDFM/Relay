import Ionicons from "@expo/vector-icons/Ionicons";
import { Link } from "expo-router";
import { Tabs } from "expo-router/js-tabs";
import type { ComponentProps } from "react";
import { Pressable, View, type ColorValue } from "react-native";

import { useColors } from "@/components/theme";
import { Badge } from "@/components/ui";
import { useT } from "@/lib/i18n";
import { useRelay } from "@/store/relay";

type IconName = ComponentProps<typeof Ionicons>["name"];

function tabIcon(name: IconName) {
    return function TabIcon({ color, size }: { color: ColorValue; size: number }) {
        return <Ionicons name={name} color={typeof color === "string" ? color : undefined} size={size} />;
    };
}

function HeaderActions() {
    const t = useT();
    const colors = useColors();
    const notifications = useRelay((state) => state.notifications.length);

    return (
        <View className="mr-2 flex-row items-center">
            <Link href="/notifications" asChild>
                <Pressable
                    accessibilityLabel={t("notifications.title")}
                    hitSlop={8}
                    className="flex-row items-center p-2"
                >
                    <Ionicons name="notifications-outline" size={22} color={colors.text} />
                    {notifications > 0 ? (
                        <View className="absolute right-0 top-0">
                            <Badge count={notifications} />
                        </View>
                    ) : null}
                </Pressable>
            </Link>
            <Link href="/help" asChild>
                <Pressable accessibilityLabel={t("help.title")} hitSlop={8} className="p-2">
                    <Ionicons name="help-circle-outline" size={24} color={colors.text} />
                </Pressable>
            </Link>
        </View>
    );
}

export default function TabsLayout() {
    const t = useT();
    const colors = useColors();
    const unread = useRelay((state) => Object.values(state.unread).reduce((sum, count) => sum + count, 0));

    return (
        <Tabs
            screenOptions={{
                tabBarActiveTintColor: colors.tint,
                tabBarInactiveTintColor: colors.muted,
                headerRight: () => <HeaderActions />,
            }}
        >
            <Tabs.Screen
                name="index"
                options={{ title: t("tabs.home"), tabBarIcon: tabIcon("home-outline"), tabBarButtonTestID: "tab.home" }}
            />
            <Tabs.Screen
                name="chats"
                options={{
                    title: t("tabs.chats"),
                    tabBarButtonTestID: "tab.chats",
                    headerShown: false,
                    tabBarIcon: tabIcon("chatbubbles-outline"),
                    tabBarBadge: unread > 0 ? (unread > 99 ? "99+" : unread) : undefined,
                }}
            />
            <Tabs.Screen
                name="profile"
                options={{
                    title: t("tabs.profile"),
                    tabBarIcon: tabIcon("person-outline"),
                    tabBarButtonTestID: "tab.profile",
                }}
            />
            <Tabs.Screen
                name="settings"
                options={{
                    title: t("tabs.settings"),
                    tabBarIcon: tabIcon("settings-outline"),
                    tabBarButtonTestID: "tab.settings",
                }}
            />
        </Tabs>
    );
}
