import { File, Paths } from "expo-file-system";
import { Platform } from "react-native";

import type { OutgoingMessage } from "@/store/reducers";

/**
 * Keeps the messages not yet confirmed by the server between launches, so that a message written
 * offline is still sent after the app was closed.
 * - Native: a file in the app's private documents folder (the keychain used for the session is
 *   meant for small secrets, not for a list of messages).
 * - Web: localStorage.
 * The file names its owner: it is only given back to the same user, and removed on logout.
 */

export interface StoredOutbox {
    userId: number;
    outbox: Record<number, OutgoingMessage[]>;
}

const NAME = "relay.outbox.json";
const isWeb = Platform.OS === "web";

/** Writes run one after the other: a slow write never lands after a later one. */
let lastWrite: Promise<void> = Promise.resolve();
function serial(task: () => Promise<void> | void): Promise<void> {
    lastWrite = lastWrite.then(task, task);
    return lastWrite;
}

async function read(): Promise<string | null> {
    if (isWeb) return typeof localStorage === "undefined" ? null : localStorage.getItem(NAME);
    const file = new File(Paths.document, NAME);
    return file.exists ? file.text() : null;
}

function isOutgoing(value: unknown): value is OutgoingMessage {
    const item = value as OutgoingMessage;
    return (
        typeof item === "object" &&
        item !== null &&
        typeof item.clientId === "string" &&
        typeof item.channelId === "number" &&
        typeof item.content === "string" &&
        typeof item.createdAt === "string" &&
        (item.status === "sending" || item.status === "failed")
    );
}

export async function loadOutbox(): Promise<StoredOutbox | null> {
    try {
        const raw = await read();
        if (!raw) return null;
        const stored = JSON.parse(raw) as StoredOutbox;
        if (typeof stored.userId !== "number" || typeof stored.outbox !== "object" || !stored.outbox) return null;
        const outbox: Record<number, OutgoingMessage[]> = {};
        for (const [channelId, list] of Object.entries(stored.outbox)) {
            const items = Array.isArray(list) ? list.filter(isOutgoing) : [];
            if (items.length) outbox[Number(channelId)] = items;
        }
        return { userId: stored.userId, outbox };
    } catch {
        // Unreadable file: start with an empty outbox.
        return null;
    }
}

export function saveOutbox(stored: StoredOutbox): Promise<void> {
    const raw = JSON.stringify(stored);
    return serial(async () => {
        try {
            if (isWeb) {
                if (typeof localStorage !== "undefined") localStorage.setItem(NAME, raw);
                return;
            }
            await new File(Paths.document, NAME).write(raw);
        } catch {
            // Full disk: the messages stay queued in memory for this launch.
        }
    });
}

export function clearOutbox(): Promise<void> {
    return serial(() => {
        try {
            if (isWeb) {
                if (typeof localStorage !== "undefined") localStorage.removeItem(NAME);
                return;
            }
            const file = new File(Paths.document, NAME);
            if (file.exists) file.delete();
        } catch {
            // Nothing to remove.
        }
    });
}
