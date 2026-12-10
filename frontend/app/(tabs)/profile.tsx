import { Image, ScrollView, Text, View } from "react-native";

import { ConnectionBanner } from "@/components/ConnectionBanner";
import { useT } from "@/lib/i18n";
import { useRelay } from "@/store/relay";

const profilePicture = require("@/assets/images/best-teacher.png");

export default function ProfileScreen() {
    const t = useT();
    const user = useRelay((state) => state.user);
    const connection = useRelay((state) => state.connection);
    const serverCount = useRelay((state) => Object.keys(state.servers).length);
    const chatCount = useRelay((state) => Object.keys(state.channels).length);
    const online = connection === "open";

    return (
        <View className="flex-1 bg-white dark:bg-slate-900">
            <ConnectionBanner />
            <ScrollView contentContainerClassName="items-center p-8">
                <Image
                    source={profilePicture}
                    accessibilityIgnoresInvertColors
                    className="h-40 w-40 rounded-3xl"
                    style={{ width: 160, height: 160 }}
                />
                <Text className="mt-4 text-2xl font-bold text-slate-900 dark:text-slate-100">{user?.name}</Text>
                <View className="mt-2 flex-row items-center gap-2">
                    <View className={`h-2.5 w-2.5 rounded-full ${online ? "bg-emerald-500" : "bg-slate-400"}`} />
                    <Text className="text-slate-500 dark:text-slate-400">
                        {online ? t("profile.online") : t("profile.offline")}
                    </Text>
                </View>

                <View className="mt-8 w-full max-w-sm flex-row gap-3">
                    <Stat label={t("profile.servers")} value={serverCount} />
                    <Stat label={t("profile.chats")} value={chatCount} />
                </View>
            </ScrollView>
        </View>
    );
}

function Stat({ label, value }: { label: string; value: number }) {
    return (
        <View className="flex-1 items-center rounded-2xl bg-slate-100 p-4 dark:bg-slate-800">
            <Text className="text-2xl font-bold text-slate-900 dark:text-slate-100">{value}</Text>
            <Text className="text-sm text-slate-500 dark:text-slate-400">{label}</Text>
        </View>
    );
}
