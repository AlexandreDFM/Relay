import { Stack } from "expo-router";

import { useColors } from "@/components/theme";
import { useT } from "@/lib/i18n";

export default function ChatsLayout() {
    const t = useT();
    const colors = useColors();
    return (
        // iOS 26 native headers are transparent by default: the list would start under them.
        <Stack screenOptions={{ headerTransparent: false, headerStyle: { backgroundColor: colors.background } }}>
            <Stack.Screen name="index" options={{ title: t("chats.title") }} />
            <Stack.Screen name="[chatId]" options={{ title: "" }} />
        </Stack>
    );
}
