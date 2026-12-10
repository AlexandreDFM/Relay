import * as SecureStore from "expo-secure-store";
import { Platform } from "react-native";

import type { User } from "./protocol";

/**
 * Small persistent key/value storage.
 * - Native: the OS keychain / keystore (expo-secure-store), encrypted at rest.
 * - Web: localStorage. The session token is stored there only when the user chooses to stay
 *   signed in; it can be revoked by logging out.
 */

const isWeb = Platform.OS === "web";

export async function getItem(key: string): Promise<string | null> {
    if (isWeb) return typeof localStorage === "undefined" ? null : localStorage.getItem(key);
    return SecureStore.getItemAsync(key);
}

export async function setItem(key: string, value: string): Promise<void> {
    if (isWeb) {
        if (typeof localStorage !== "undefined") localStorage.setItem(key, value);
        return;
    }
    await SecureStore.setItemAsync(key, value);
}

export async function removeItem(key: string): Promise<void> {
    if (isWeb) {
        if (typeof localStorage !== "undefined") localStorage.removeItem(key);
        return;
    }
    await SecureStore.deleteItemAsync(key);
}

/** Session kept between launches when the user chose to stay signed in. */
export interface StoredSession {
    /** Session token issued by the server (never the password). */
    token: string;
    /** Last known profile, to show the app before the server answers. */
    user?: User;
}

const SESSION_KEY = "relay.session";
/** Earlier versions stored the password here: removed on start. */
const LEGACY_CREDENTIALS_KEY = "relay.credentials";

export async function loadSession(): Promise<StoredSession | null> {
    try {
        await removeItem(LEGACY_CREDENTIALS_KEY);
        const raw = await getItem(SESSION_KEY);
        if (!raw) return null;
        const session = JSON.parse(raw) as StoredSession;
        return typeof session.token === "string" && session.token ? session : null;
    } catch {
        return null;
    }
}

export async function saveSession(session: StoredSession): Promise<void> {
    await setItem(SESSION_KEY, JSON.stringify(session));
}

export async function clearSession(): Promise<void> {
    await removeItem(SESSION_KEY);
}
