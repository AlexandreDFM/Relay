import Constants from "expo-constants";
import { Platform } from "react-native";

const DEFAULT_PORT = 8080;

/**
 * WebSocket URL of the Relay server:
 * 1. EXPO_PUBLIC_WS_URL when set;
 * 2. on the web, the host serving the page;
 * 3. on a device or emulator in development, the machine running Metro;
 * 4. localhost.
 */
export function resolveServerUrl(): string {
    const configured = process.env.EXPO_PUBLIC_WS_URL;
    if (configured) return configured;

    if (Platform.OS === "web" && typeof window !== "undefined" && window.location?.hostname) {
        const secure = window.location.protocol === "https:";
        return `${secure ? "wss" : "ws"}://${window.location.hostname}:${DEFAULT_PORT}`;
    }

    const hostUri = Constants.expoConfig?.hostUri;
    const host = hostUri?.split(":")[0];
    if (host) return `ws://${host}:${DEFAULT_PORT}`;

    return `ws://localhost:${DEFAULT_PORT}`;
}
