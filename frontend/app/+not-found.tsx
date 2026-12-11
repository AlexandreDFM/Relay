import { Link, Stack } from "expo-router";
import { Text, View } from "react-native";

import { useT } from "@/lib/i18n";

export default function NotFoundScreen() {
    const t = useT();
    return (
        <>
            <Stack.Screen options={{ title: "Oops!", headerShown: true }} />
            <View className="flex-1 items-center justify-center bg-white p-6 dark:bg-slate-900">
                <Text className="text-xl font-bold text-slate-900 dark:text-slate-100">{t("notFound.title")}</Text>
                <Link href="/" className="mt-4 py-4">
                    <Text className="text-brand-500">{t("notFound.goHome")}</Text>
                </Link>
            </View>
        </>
    );
}
