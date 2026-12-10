import { Stack } from "expo-router";

import { useT } from "@/lib/i18n";

export default function ChatsLayout() {
    const t = useT();
    return (
        <Stack>
            <Stack.Screen name="index" options={{ title: t("chats.title") }} />
            <Stack.Screen name="[chatId]" options={{ title: "" }} />
        </Stack>
    );
}
