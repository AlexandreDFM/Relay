import Ionicons from "@expo/vector-icons/Ionicons";
import { Link, Stack } from "expo-router";
import { Pressable } from "react-native";

import { useColors } from "@/components/theme";
import { useT } from "@/lib/i18n";

export default function ChatsLayout() {
    const t = useT();
    const colors = useColors();
    return (
        // iOS 26 native headers are transparent by default: the list would start under them.
        <Stack screenOptions={{ headerTransparent: false, headerStyle: { backgroundColor: colors.background } }}>
            <Stack.Screen
                name="index"
                options={{
                    title: t("chats.title"),
                    headerRight: () => (
                        <Link href="/servers/new" asChild>
                            <Pressable
                                testID="chats.new-server"
                                accessibilityRole="button"
                                accessibilityLabel={t("servers.newTitle")}
                                hitSlop={8}
                                className="px-2"
                            >
                                <Ionicons name="add" size={26} color={colors.text} />
                            </Pressable>
                        </Link>
                    ),
                }}
            />
            <Stack.Screen name="[chatId]" options={{ title: "" }} />
        </Stack>
    );
}
