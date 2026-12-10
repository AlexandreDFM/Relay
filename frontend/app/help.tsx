import { ScrollView, Text } from "react-native";

import { useT } from "@/lib/i18n";

export default function HelpScreen() {
    const t = useT();
    const paragraphs = [t("help.intro"), t("help.chats"), t("help.presence"), t("help.offline")];
    return (
        <ScrollView className="flex-1 bg-white dark:bg-slate-900" contentContainerClassName="gap-4 p-6">
            {paragraphs.map((text) => (
                <Text key={text} className="text-base leading-6 text-slate-700 dark:text-slate-300">
                    {text}
                </Text>
            ))}
        </ScrollView>
    );
}
