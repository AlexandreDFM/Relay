import { Text, View } from "react-native";

import { useT } from "@/lib/i18n";
import { useRelay } from "@/store/relay";

/** Thin banner shown while the WebSocket is not ready. */
export function ConnectionBanner() {
    const t = useT();
    const connection = useRelay((state) => state.connection);
    if (connection === "open" || connection === "idle") return null;

    const offline = connection === "closed";
    return (
        <View accessibilityRole="alert" className={`px-4 py-1.5 ${offline ? "bg-amber-500" : "bg-slate-500"}`}>
            <Text className="text-center text-xs font-medium text-white">
                {offline ? t("connection.offline") : t("connection.connecting")}
            </Text>
        </View>
    );
}
