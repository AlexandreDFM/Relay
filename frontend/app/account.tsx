import { useFocusEffect } from "expo-router";
import { useHeaderHeight } from "expo-router/react-navigation";
import { useCallback, useState } from "react";
import { ActivityIndicator, Keyboard, KeyboardAvoidingView, Pressable, ScrollView, Text, View } from "react-native";

import { ConnectionBanner } from "@/components/ConnectionBanner";
import { useColors } from "@/components/theme";
import { Button, ConfirmDialog, SectionTitle, TextField } from "@/components/ui";
import { localeOf, useT, type TranslationKey } from "@/lib/i18n";
import { parseDate, RelayError, type Session } from "@/lib/protocol";
import { usePreferences } from "@/store/preferences";
import { useRelay } from "@/store/relay";

const MIN_PASSWORD = 8;

/** Message for an error of the account requests. */
function errorKey(error: unknown): TranslationKey {
    if (!(error instanceof RelayError)) return "account.failed";
    if (error.code === "UNAUTHORIZED") return "account.wrongPassword";
    if (error.code === "RATE_LIMITED") return "auth.rateLimited";
    if (error.code === "CONFLICT") return "account.ownsServers";
    return "account.failed";
}

function Feedback({ text, success }: { text: string | null; success?: boolean }) {
    if (!text) return null;
    return (
        <Text
            accessibilityRole="alert"
            className={`mx-4 mt-2 text-sm ${success ? "text-emerald-600 dark:text-emerald-400" : "text-red-600 dark:text-red-400"}`}
        >
            {text}
        </Text>
    );
}

function PasswordSection() {
    const t = useT();
    const changePassword = useRelay((state) => state.changePassword);
    const [current, setCurrent] = useState("");
    const [next, setNext] = useState("");
    const [confirm, setConfirm] = useState("");
    const [busy, setBusy] = useState(false);
    const [message, setMessage] = useState<{ text: string; success?: boolean } | null>(null);

    const submit = async () => {
        if (next.length < MIN_PASSWORD)
            return setMessage({ text: t("auth.passwordTooShort", { count: MIN_PASSWORD }) });
        if (next !== confirm) return setMessage({ text: t("auth.passwordsDontMatch") });
        setBusy(true);
        setMessage(null);
        try {
            await changePassword(current, next);
            setCurrent("");
            setNext("");
            setConfirm("");
            setMessage({ text: t("account.passwordChanged"), success: true });
        } catch (error) {
            setMessage({ text: t(errorKey(error)) });
        } finally {
            setBusy(false);
        }
    };

    return (
        <>
            <SectionTitle>{t("account.passwordTitle")}</SectionTitle>
            <View className="mx-4 gap-3">
                <TextField
                    testID="account.current-password"
                    label={t("account.currentPassword")}
                    value={current}
                    onChangeText={setCurrent}
                    secureTextEntry
                    autoComplete="current-password"
                    textContentType="password"
                />
                <TextField
                    testID="account.new-password"
                    label={t("account.newPassword")}
                    value={next}
                    onChangeText={setNext}
                    secureTextEntry
                    autoComplete="new-password"
                    textContentType="newPassword"
                />
                <TextField
                    testID="account.confirm-password"
                    label={t("account.confirmPassword")}
                    value={confirm}
                    onChangeText={setConfirm}
                    secureTextEntry
                    autoComplete="new-password"
                    textContentType="newPassword"
                />
                <Button
                    testID="account.change-password"
                    title={t("account.changePassword")}
                    loading={busy}
                    disabled={!current || !next || !confirm}
                    onPress={() => void submit()}
                />
            </View>
            <Feedback text={message?.text ?? null} success={message?.success} />
        </>
    );
}

function SessionsSection() {
    const t = useT();
    const colors = useColors();
    const language = usePreferences((state) => state.language);
    const listSessions = useRelay((state) => state.listSessions);
    const revokeSession = useRelay((state) => state.revokeSession);
    const [sessions, setSessions] = useState<Session[] | null>(null);
    const [revoking, setRevoking] = useState<Session | null>(null);
    // A key, not a text: `load` must not depend on `t`, or the focus effect would run on every render.
    const [error, setError] = useState<TranslationKey | null>(null);

    const load = useCallback(() => {
        listSessions()
            .then((list) => {
                setSessions(list);
                setError(null);
            })
            .catch((caught) => setError(errorKey(caught)));
    }, [listSessions]);

    useFocusEffect(load);

    const confirmRevoke = async () => {
        const session = revoking;
        setRevoking(null);
        if (!session) return;
        try {
            await revokeSession(session);
            if (!session.current) load();
        } catch (caught) {
            setError(errorKey(caught));
        }
    };

    const formatDate = (iso: string) =>
        parseDate(iso).toLocaleString(localeOf(language), { dateStyle: "medium", timeStyle: "short" });

    return (
        <>
            <SectionTitle>{t("account.sessionsTitle")}</SectionTitle>
            {sessions === null && !error ? (
                <ActivityIndicator className="my-2" color={colors.tint} />
            ) : (
                <View className="mx-4 overflow-hidden rounded-xl bg-slate-100 dark:bg-slate-800">
                    {(sessions ?? []).map((session, index) => (
                        <View
                            key={session.id}
                            testID={`account.session.${session.current ? "current" : "other"}`}
                            className={`flex-row items-center px-4 py-3 ${index > 0 ? "border-t border-slate-200 dark:border-slate-700" : ""}`}
                        >
                            <View className="flex-1">
                                <Text className="text-slate-900 dark:text-slate-100">
                                    {session.device ?? t("account.unknownDevice")}
                                    {session.current ? ` · ${t("account.thisDevice")}` : ""}
                                </Text>
                                <Text className="text-xs text-slate-500 dark:text-slate-400">
                                    {t("account.lastSeen", { date: formatDate(session.lastSeenAt) })}
                                </Text>
                            </View>
                            <Pressable
                                accessibilityRole="button"
                                accessibilityLabel={`${t("account.signOutDevice")} ${session.device ?? ""}`}
                                testID="account.session.revoke"
                                onPress={() => setRevoking(session)}
                                hitSlop={6}
                            >
                                <Text className="text-sm font-medium text-red-600 dark:text-red-400">
                                    {t("account.signOutDevice")}
                                </Text>
                            </Pressable>
                        </View>
                    ))}
                </View>
            )}
            <Feedback text={error ? t(error) : null} />

            <ConfirmDialog
                visible={revoking !== null}
                message={t("account.signOutDeviceConfirm")}
                confirmLabel={t("account.signOutDevice")}
                cancelLabel={t("common.cancel")}
                onCancel={() => setRevoking(null)}
                onConfirm={() => void confirmRevoke()}
            />
        </>
    );
}

function DeleteSection() {
    const t = useT();
    const deleteAccount = useRelay((state) => state.deleteAccount);
    const [password, setPassword] = useState("");
    const [confirming, setConfirming] = useState(false);
    const [busy, setBusy] = useState(false);
    const [error, setError] = useState<string | null>(null);

    const confirmDelete = async () => {
        setConfirming(false);
        setBusy(true);
        setError(null);
        try {
            // On success the session is forgotten and the app goes back to the login screen.
            await deleteAccount(password);
        } catch (caught) {
            setError(t(errorKey(caught)));
            setBusy(false);
        }
    };

    return (
        <>
            <SectionTitle>{t("account.deleteTitle")}</SectionTitle>
            <Text className="mx-4 mb-3 text-sm text-slate-600 dark:text-slate-300">{t("account.deleteHint")}</Text>
            <View className="mx-4 gap-3">
                <TextField
                    testID="account.delete-password"
                    label={t("account.password")}
                    value={password}
                    onChangeText={setPassword}
                    secureTextEntry
                    autoComplete="current-password"
                    textContentType="password"
                />
                <Button
                    testID="account.delete"
                    variant="danger"
                    title={t("account.deleteButton")}
                    loading={busy}
                    disabled={!password}
                    onPress={() => {
                        // On iOS a dialog opened while the keyboard is closing may never show.
                        Keyboard.dismiss();
                        setConfirming(true);
                    }}
                />
            </View>
            <Feedback text={error} />

            <ConfirmDialog
                visible={confirming}
                message={t("account.deleteConfirm")}
                confirmLabel={t("account.deleteButton")}
                cancelLabel={t("common.cancel")}
                onCancel={() => setConfirming(false)}
                onConfirm={() => void confirmDelete()}
            />
        </>
    );
}

export default function AccountScreen() {
    const headerHeight = useHeaderHeight();
    return (
        // The password fields must stay above the keyboard (Android 15+ no longer shrinks the window).
        <KeyboardAvoidingView
            className="flex-1 bg-white dark:bg-slate-900"
            behavior="padding"
            keyboardVerticalOffset={headerHeight}
        >
            <ConnectionBanner />
            <ScrollView contentContainerClassName="pb-10" keyboardShouldPersistTaps="handled">
                <PasswordSection />
                <SessionsSection />
                <DeleteSection />
            </ScrollView>
        </KeyboardAvoidingView>
    );
}
