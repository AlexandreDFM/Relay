import { router } from "expo-router";
import { useState } from "react";
import { Pressable, ScrollView, Text, View } from "react-native";

import { ConnectionBanner } from "@/components/ConnectionBanner";
import { Button, ConfirmDialog, SectionTitle } from "@/components/ui";
import { languages, useT, type Language } from "@/lib/i18n";
import { usePreferences, type ThemePreference } from "@/store/preferences";
import { useRelay } from "@/store/relay";

interface Option<T> {
    value: T;
    label: string;
}

function Segmented<T extends string>({
    options,
    value,
    onChange,
}: {
    options: Option<T>[];
    value: T;
    onChange: (value: T) => void;
}) {
    return (
        <View accessibilityRole="radiogroup" className="mx-4 flex-row rounded-xl bg-slate-100 p-1 dark:bg-slate-800">
            {options.map((option) => {
                const selected = option.value === value;
                return (
                    <Pressable
                        key={option.value}
                        accessibilityRole="radio"
                        accessibilityState={{ selected }}
                        onPress={() => onChange(option.value)}
                        className={`flex-1 items-center rounded-lg py-2 ${selected ? "bg-white shadow-sm dark:bg-slate-600" : ""}`}
                    >
                        <Text
                            className={`text-sm ${selected ? "font-semibold text-slate-900 dark:text-white" : "text-slate-500 dark:text-slate-300"}`}
                        >
                            {option.label}
                        </Text>
                    </Pressable>
                );
            })}
        </View>
    );
}

const languageNames: Record<Language, string> = { fr: "Français", en: "English" };

export default function SettingsScreen() {
    const t = useT();
    const theme = usePreferences((state) => state.theme);
    const language = usePreferences((state) => state.language);
    const setTheme = usePreferences((state) => state.setTheme);
    const setLanguage = usePreferences((state) => state.setLanguage);
    const user = useRelay((state) => state.user);
    const serverUrl = useRelay((state) => state.serverUrl);
    const connection = useRelay((state) => state.connection);
    const logout = useRelay((state) => state.logout);
    const [confirmLogout, setConfirmLogout] = useState(false);

    const themes: Option<ThemePreference>[] = [
        { value: "system", label: t("settings.themeSystem") },
        { value: "light", label: t("settings.themeLight") },
        { value: "dark", label: t("settings.themeDark") },
    ];

    return (
        <View className="flex-1 bg-white dark:bg-slate-900">
            <ConnectionBanner />
            <ScrollView contentContainerClassName="pb-10">
                <SectionTitle>{t("settings.appearance")}</SectionTitle>
                <Segmented options={themes} value={theme} onChange={setTheme} />

                <SectionTitle>{t("settings.language")}</SectionTitle>
                <Segmented
                    options={languages.map((value) => ({ value, label: languageNames[value] }))}
                    value={language}
                    onChange={setLanguage}
                />

                <SectionTitle>{t("settings.server")}</SectionTitle>
                <View className="mx-4 rounded-xl bg-slate-100 p-4 dark:bg-slate-800">
                    <Text selectable className="text-slate-900 dark:text-slate-100">
                        {serverUrl}
                    </Text>
                    <Text className="mt-1 text-sm text-slate-500 dark:text-slate-400">
                        {t("settings.status")} : {connection}
                    </Text>
                </View>

                <SectionTitle>{t("settings.account")}</SectionTitle>
                <Text className="mx-4 mb-4 text-slate-700 dark:text-slate-300">
                    {t("settings.signedInAs", { name: user?.name ?? "" })}
                </Text>
                <Button
                    testID="settings.account"
                    className="mx-4 mb-3"
                    variant="secondary"
                    title={t("settings.manageAccount")}
                    onPress={() => router.push("/account")}
                />
                <Button
                    className="mx-4"
                    variant="danger"
                    title={t("settings.logout")}
                    onPress={() => setConfirmLogout(true)}
                />
            </ScrollView>

            <ConfirmDialog
                visible={confirmLogout}
                message={t("settings.logoutConfirm")}
                confirmLabel={t("settings.logout")}
                cancelLabel={t("common.cancel")}
                onCancel={() => setConfirmLogout(false)}
                onConfirm={() => {
                    setConfirmLogout(false);
                    void logout();
                }}
            />
        </View>
    );
}
