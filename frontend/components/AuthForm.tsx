import { Link } from "expo-router";
import { useRef, useState } from "react";
import {
    Image,
    KeyboardAvoidingView,
    Platform,
    ScrollView,
    Switch,
    Text,
    View,
    type TextInputInstance,
} from "react-native";
import { SafeAreaView } from "react-native-safe-area-context";

import { ConnectionBanner } from "@/components/ConnectionBanner";
import { Button, TextField } from "@/components/ui";
import { useT, type TranslationKey } from "@/lib/i18n";
import { RelayError } from "@/lib/protocol";
import { useRelay } from "@/store/relay";

const logo = require("@/assets/images/logos/relay-logo-full.png");

const MIN_PASSWORD = 8;

function errorKey(error: unknown): TranslationKey | null {
    if (!(error instanceof RelayError)) return "auth.failed";
    switch (error.code) {
        case "UNAUTHORIZED":
            return "auth.invalidCredentials";
        case "CONFLICT":
            return "auth.nameTaken";
        case "RATE_LIMITED":
            return "auth.rateLimited";
        case "NETWORK":
            return "connection.offline";
        case "BAD_REQUEST":
            return null; // the server message is more precise
        default:
            return "auth.failed";
    }
}

/** Login and registration form. */
export function AuthForm({ mode }: { mode: "login" | "register" }) {
    const t = useT();
    const login = useRelay((state) => state.login);
    const register = useRelay((state) => state.register);
    const sessionExpired = useRelay((state) => state.sessionExpired);

    const [name, setName] = useState("");
    const [password, setPassword] = useState("");
    const [confirmation, setConfirmation] = useState("");
    const [remember, setRemember] = useState(true);
    const [error, setError] = useState<string | null>(null);
    const [busy, setBusy] = useState(false);

    const passwordRef = useRef<TextInputInstance>(null);
    const confirmationRef = useRef<TextInputInstance>(null);

    const isRegister = mode === "register";
    const canSubmit = name.trim().length > 0 && password.length > 0 && (!isRegister || confirmation.length > 0);

    const submit = async () => {
        if (!canSubmit || busy) return;
        if (isRegister && password.length < MIN_PASSWORD) {
            setError(t("auth.passwordTooShort", { count: MIN_PASSWORD }));
            return;
        }
        if (isRegister && password !== confirmation) {
            setError(t("auth.passwordsDontMatch"));
            return;
        }
        setBusy(true);
        setError(null);
        try {
            if (isRegister) await register(name.trim(), password, remember);
            else await login(name.trim(), password, remember);
        } catch (caught) {
            const key = errorKey(caught);
            setError(key ? t(key) : (caught as Error).message);
        } finally {
            setBusy(false);
        }
    };

    return (
        <SafeAreaView className="flex-1 bg-white dark:bg-slate-900">
            <ConnectionBanner />
            <KeyboardAvoidingView className="flex-1" behavior={Platform.OS === "ios" ? "padding" : undefined}>
                <ScrollView contentContainerClassName="grow justify-center p-6" keyboardShouldPersistTaps="handled">
                    <View className="w-full max-w-sm self-center">
                        <Image
                            source={logo}
                            accessibilityIgnoresInvertColors
                            className="mb-2 self-center"
                            style={{ width: 200, height: 100 }}
                            resizeMode="contain"
                        />
                        <Text className="mb-8 text-center text-slate-500 dark:text-slate-400">{t("auth.tagline")}</Text>

                        {sessionExpired && !isRegister ? (
                            <Text className="mb-4 text-center text-amber-600">{t("auth.sessionExpired")}</Text>
                        ) : null}

                        <TextField
                            className="mb-4"
                            testID="auth.username"
                            label={t("auth.username")}
                            value={name}
                            onChangeText={setName}
                            autoCapitalize="none"
                            autoCorrect={false}
                            autoComplete="username"
                            textContentType="username"
                            returnKeyType="next"
                            onSubmitEditing={() => passwordRef.current?.focus()}
                        />
                        <TextField
                            ref={passwordRef}
                            className="mb-4"
                            testID="auth.password"
                            label={t("auth.password")}
                            value={password}
                            onChangeText={setPassword}
                            secureTextEntry
                            autoComplete={isRegister ? "new-password" : "current-password"}
                            textContentType={isRegister ? "newPassword" : "password"}
                            returnKeyType={isRegister ? "next" : "go"}
                            onSubmitEditing={() => (isRegister ? confirmationRef.current?.focus() : void submit())}
                        />
                        {isRegister ? (
                            <TextField
                                ref={confirmationRef}
                                className="mb-4"
                                testID="auth.confirm-password"
                                label={t("auth.confirmPassword")}
                                value={confirmation}
                                onChangeText={setConfirmation}
                                secureTextEntry
                                autoComplete="new-password"
                                textContentType="newPassword"
                                returnKeyType="go"
                                onSubmitEditing={() => void submit()}
                            />
                        ) : null}

                        <View className="mb-4 flex-row items-center justify-between">
                            <Text className="flex-1 text-slate-700 dark:text-slate-300">{t("auth.rememberMe")}</Text>
                            <Switch
                                value={remember}
                                onValueChange={setRemember}
                                accessibilityLabel={t("auth.rememberMe")}
                            />
                        </View>

                        {error ? (
                            <Text accessibilityRole="alert" className="mb-4 text-center text-red-600 dark:text-red-400">
                                {error}
                            </Text>
                        ) : null}

                        <Button
                            testID="auth.submit"
                            title={isRegister ? t("auth.register") : t("auth.login")}
                            onPress={() => void submit()}
                            disabled={!canSubmit}
                            loading={busy}
                        />

                        <View className="mt-6 flex-row items-center justify-center gap-1">
                            <Text className="text-slate-500 dark:text-slate-400">
                                {isRegister ? t("auth.haveAccount") : t("auth.noAccount")}
                            </Text>
                            <Link href={isRegister ? "/login" : "/register"} replace>
                                <Text className="font-semibold text-brand-500">
                                    {isRegister ? t("auth.signIn") : t("auth.signUp")}
                                </Text>
                            </Link>
                        </View>
                    </View>
                </ScrollView>
            </KeyboardAvoidingView>
        </SafeAreaView>
    );
}
