import * as SecureStore from "expo-secure-store";
import { Platform } from "react-native";

import type { User } from "./protocol";

/**
 * Small persistent key/value storage.
 * - Native: the OS keychain / keystore (expo-secure-store), encrypted at rest.
 * - Web: localStorage, used for non-sensitive values only.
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

/**
 * Credentials are needed to log in again after a reconnection until the server issues
 * session tokens (UPDATE.md, phase 2). They are only persisted where storage is encrypted.
 */
export const canPersistCredentials = !isWeb;

export interface Credentials {
    name: string;
    password: string;
    /** Last known profile, to show the app before the server answers. */
    user?: User;
}

const CREDENTIALS_KEY = "relay.credentials";

export async function loadCredentials(): Promise<Credentials | null> {
    if (!canPersistCredentials) return null;
    try {
        const raw = await getItem(CREDENTIALS_KEY);
        return raw ? (JSON.parse(raw) as Credentials) : null;
    } catch {
        return null;
    }
}

export async function saveCredentials(credentials: Credentials): Promise<void> {
    if (canPersistCredentials) await setItem(CREDENTIALS_KEY, JSON.stringify(credentials));
}

export async function clearCredentials(): Promise<void> {
    if (canPersistCredentials) await removeItem(CREDENTIALS_KEY);
}
