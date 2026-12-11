import Constants from "expo-constants";
import { Platform } from "react-native";

const DEFAULT_PORT = 8080;

type PageLocation = Pick<Location, "protocol" | "host" | "hostname">;

/**
 * Resolves a server URL against the page on the web:
 * - a path ("/ws") goes to the same host as the page, in wss:// when the page uses https://;
 * - an empty value goes to port 8080 of the page's host.
 * Absolute URLs are returned unchanged.
 */
export function webServerUrl(configured: string | undefined, location: PageLocation): string {
    const scheme = location.protocol === "https:" ? "wss" : "ws";
    if (configured?.startsWith("/")) return `${scheme}://${location.host}${configured}`;
    if (configured) return configured;
    return `${scheme}://${location.hostname}:${DEFAULT_PORT}`;
}

/**
 * WebSocket URL of the Relay server:
 * 1. on the web, EXPO_PUBLIC_WS_URL resolved against the page (see webServerUrl);
 * 2. elsewhere, EXPO_PUBLIC_WS_URL when it is an absolute URL;
 * 3. on a device or emulator in development, the machine running Metro;
 * 4. localhost.
 */
export function resolveServerUrl(): string {
    const configured = process.env.EXPO_PUBLIC_WS_URL || undefined;

    if (Platform.OS === "web" && typeof window !== "undefined" && window.location?.hostname) {
        return webServerUrl(configured, window.location);
    }
    if (configured && !configured.startsWith("/")) return configured;

    const hostUri = Constants.expoConfig?.hostUri;
    const host = hostUri?.split(":")[0];
    if (host) return `ws://${host}:${DEFAULT_PORT}`;

    return `ws://localhost:${DEFAULT_PORT}`;
}
