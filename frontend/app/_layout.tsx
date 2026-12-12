import "../assets/global.css";

import { DarkTheme, DefaultTheme, SplashScreen, Stack, ThemeProvider, type Theme } from "expo-router";
import { StatusBar } from "expo-status-bar";
import { useColorScheme } from "nativewind";
import { useEffect, useMemo } from "react";
import { AppState } from "react-native";

import { palette } from "@/components/theme";
import { useT } from "@/lib/i18n";
import { usePreferences } from "@/store/preferences";
import { client, useRelay } from "@/store/relay";

export { ErrorBoundary } from "expo-router";

void SplashScreen.preventAutoHideAsync();

export default function RootLayout() {
    const t = useT();
    const user = useRelay((state) => state.user);
    const relayReady = useRelay((state) => state.hydrated);
    const preferencesReady = usePreferences((state) => state.hydrated);
    const theme = usePreferences((state) => state.theme);
    const { colorScheme, setColorScheme } = useColorScheme();

    useEffect(() => {
        void usePreferences.getState().hydrate();
        void useRelay.getState().hydrate();
    }, []);

    useEffect(() => {
        setColorScheme(theme);
    }, [theme, setColorScheme]);

    useEffect(() => {
        if (relayReady && preferencesReady) void SplashScreen.hideAsync();
    }, [relayReady, preferencesReady]);

    // Mobile OSes suspend sockets in the background: reconnect as soon as the app is back.
    useEffect(() => {
        const subscription = AppState.addEventListener("change", (state) => {
            if (state === "active") client.reconnectNow();
        });
        return () => subscription.remove();
    }, []);

    const navigationTheme = useMemo<Theme>(() => {
        const dark = colorScheme === "dark";
        const base = dark ? DarkTheme : DefaultTheme;
        const colors = dark ? palette.dark : palette.light;
        return {
            ...base,
            colors: {
                ...base.colors,
                primary: colors.tint,
                background: colors.background,
                card: colors.background,
                text: colors.text,
                border: colors.border,
            },
        };
    }, [colorScheme]);

    if (!relayReady || !preferencesReady) return null;

    return (
        <ThemeProvider value={navigationTheme}>
            <StatusBar style={colorScheme === "dark" ? "light" : "dark"} />
            <Stack
                screenOptions={{
                    headerShown: false,
                    // iOS 26 native headers are transparent by default: keep content from sliding under them.
                    headerTransparent: false,
                    headerStyle: {
                        backgroundColor: (colorScheme === "dark" ? palette.dark : palette.light).background,
                    },
                }}
            >
                <Stack.Protected guard={!!user}>
                    <Stack.Screen name="(tabs)" />
                    <Stack.Screen
                        name="notifications"
                        options={{ presentation: "modal", headerShown: true, title: t("notifications.title") }}
                    />
                    <Stack.Screen
                        name="servers/new"
                        options={{ presentation: "modal", headerShown: true, title: t("servers.newTitle") }}
                    />
                    <Stack.Screen
                        name="servers/[serverId]"
                        options={{ headerShown: true, title: t("servers.settings"), headerBackTitle: t("tabs.chats") }}
                    />
                    <Stack.Screen
                        name="account"
                        options={{ headerShown: true, title: t("account.title"), headerBackTitle: t("tabs.settings") }}
                    />
                    <Stack.Screen
                        name="help"
                        options={{ presentation: "modal", headerShown: true, title: t("help.title") }}
                    />
                </Stack.Protected>
                <Stack.Protected guard={!user}>
                    <Stack.Screen name="(auth)" />
                </Stack.Protected>
            </Stack>
        </ThemeProvider>
    );
}
