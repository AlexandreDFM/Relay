import { router } from "expo-router";
import { useState } from "react";
import { useHeaderHeight } from "expo-router/react-navigation";
import { KeyboardAvoidingView, ScrollView, Text, View } from "react-native";

import { Button, SectionTitle, TextField } from "@/components/ui";
import { useT } from "@/lib/i18n";
import { RelayError, type Server } from "@/lib/protocol";
import { useRelay } from "@/store/relay";

export default function NewServerScreen() {
    const t = useT();
    const headerHeight = useHeaderHeight();
    const createServer = useRelay((state) => state.createServer);
    const joinServer = useRelay((state) => state.joinServer);
    const [name, setName] = useState("");
    const [code, setCode] = useState("");
    const [busy, setBusy] = useState<"create" | "join" | null>(null);
    const [error, setError] = useState<string | null>(null);

    /** Closes this screen and opens the server's first channel. */
    const open = (server: Server) => {
        const general = Object.values(useRelay.getState().channels)
            .filter((channel) => channel.serverId === server.id)
            .sort((a, b) => a.position - b.position || a.id - b.id)[0];
        router.back();
        if (general) router.push({ pathname: "/chats/[chatId]", params: { chatId: general.id } });
    };

    const run = async (action: "create" | "join") => {
        setBusy(action);
        setError(null);
        try {
            open(action === "create" ? await createServer(name.trim()) : await joinServer(code.trim()));
        } catch (caught) {
            const invalid = action === "join" && caught instanceof RelayError && caught.code === "NOT_FOUND";
            setError(invalid ? t("servers.invalidCode") : `${t("servers.failed")} : ${(caught as Error).message}`);
            setBusy(null);
        }
    };

    return (
        // Pads for the keyboard on both platforms: Android 15+ no longer shrinks the window for it.
        <KeyboardAvoidingView
            className="flex-1 bg-white dark:bg-slate-900"
            behavior="padding"
            keyboardVerticalOffset={headerHeight}
        >
            <ScrollView contentContainerClassName="pb-10" keyboardShouldPersistTaps="handled">
                <SectionTitle>{t("servers.createTitle")}</SectionTitle>
                <View className="mx-4 gap-3">
                    <TextField
                        testID="servers.name"
                        label={t("servers.name")}
                        value={name}
                        onChangeText={setName}
                        maxLength={64}
                        returnKeyType="done"
                        onSubmitEditing={() => name.trim() && void run("create")}
                    />
                    <Button
                        testID="servers.create"
                        title={t("servers.create")}
                        loading={busy === "create"}
                        disabled={!name.trim() || busy !== null}
                        onPress={() => void run("create")}
                    />
                </View>

                <SectionTitle>{t("servers.joinTitle")}</SectionTitle>
                <View className="mx-4 gap-3">
                    <TextField
                        testID="servers.code"
                        label={t("servers.code")}
                        value={code}
                        onChangeText={setCode}
                        autoCapitalize="none"
                        autoCorrect={false}
                        returnKeyType="done"
                        onSubmitEditing={() => code.trim() && void run("join")}
                    />
                    <Button
                        testID="servers.join"
                        variant="secondary"
                        title={t("servers.join")}
                        loading={busy === "join"}
                        disabled={!code.trim() || busy !== null}
                        onPress={() => void run("join")}
                    />
                </View>

                {error ? (
                    <Text accessibilityRole="alert" className="mx-4 mt-4 text-sm text-red-600 dark:text-red-400">
                        {error}
                    </Text>
                ) : null}
            </ScrollView>
        </KeyboardAvoidingView>
    );
}
