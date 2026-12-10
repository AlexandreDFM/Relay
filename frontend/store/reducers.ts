import type { Chat, Message, RelayEvent, Server, User } from "@/lib/protocol";

export interface Notification {
    id: string;
    chatId: number;
    authorId: number;
    preview: string;
    createdAt: string;
}

/** Data part of the app state, updated by replies and server events. */
export interface DataState {
    user: User | null;
    users: Record<number, User>;
    servers: Record<number, Server>;
    chats: Record<number, Chat>;
    /** Loaded message history, by chat id, oldest first. */
    messages: Record<number, Message[]>;
    unread: Record<number, number>;
    notifications: Notification[];
    activeChatId: number | null;
}

export const emptyData: DataState = {
    user: null,
    users: {},
    servers: {},
    chats: {},
    messages: {},
    unread: {},
    notifications: [],
    activeChatId: null,
};

export const MAX_NOTIFICATIONS = 50;

export function byId<T extends { id: number }>(items: T[]): Record<number, T> {
    return Object.fromEntries(items.map((item) => [item.id, item]));
}

function omit<T>(record: Record<number, T>, ...ids: number[]): Record<number, T> {
    const copy = { ...record };
    for (const id of ids) delete copy[id];
    return copy;
}

/** Inserts or replaces a message, keeping the list sorted by id. */
export function upsertMessage(list: Message[] | undefined, message: Message): Message[] {
    const messages = list ? [...list] : [];
    const index = messages.findIndex((m) => m.id === message.id);
    if (index >= 0) messages[index] = message;
    else {
        messages.push(message);
        messages.sort((a, b) => a.id - b.id);
    }
    return messages;
}

/**
 * Applies a server event. Returns the changed part of the state, and whether the client
 * should reload its lists (when the event references something it does not know).
 */
export function applyEvent(state: DataState, event: RelayEvent): { patch: Partial<DataState>; refresh: boolean } {
    switch (event.event) {
        case "message.created":
        case "message.updated": {
            const { message } = event;
            const refresh = !state.chats[message.chatId];
            const patch: Partial<DataState> = {};
            if (state.messages[message.chatId] || event.event === "message.created")
                patch.messages = {
                    ...state.messages,
                    [message.chatId]: upsertMessage(state.messages[message.chatId], message),
                };

            const fromSomeoneElse = message.authorId !== state.user?.id;
            if (event.event === "message.created" && fromSomeoneElse && state.activeChatId !== message.chatId) {
                patch.unread = { ...state.unread, [message.chatId]: (state.unread[message.chatId] ?? 0) + 1 };
                patch.notifications = [
                    {
                        id: `${message.chatId}:${message.id}`,
                        chatId: message.chatId,
                        authorId: message.authorId,
                        preview: message.content.slice(0, 120),
                        createdAt: message.createdAt,
                    },
                    ...state.notifications,
                ].slice(0, MAX_NOTIFICATIONS);
            }
            return { patch, refresh };
        }

        case "chat.created":
            return { patch: { chats: { ...state.chats, [event.chat.id]: event.chat } }, refresh: false };

        case "chat.deleted":
            return {
                patch: {
                    chats: omit(state.chats, event.chatId),
                    messages: omit(state.messages, event.chatId),
                    unread: omit(state.unread, event.chatId),
                    notifications: state.notifications.filter((n) => n.chatId !== event.chatId),
                    activeChatId: state.activeChatId === event.chatId ? null : state.activeChatId,
                },
                refresh: false,
            };

        case "server.deleted": {
            const chatIds = Object.values(state.chats)
                .filter((chat) => chat.serverId === event.serverId)
                .map((chat) => chat.id);
            return {
                patch: {
                    servers: omit(state.servers, event.serverId),
                    chats: omit(state.chats, ...chatIds),
                    messages: omit(state.messages, ...chatIds),
                    unread: omit(state.unread, ...chatIds),
                    notifications: state.notifications.filter((n) => !chatIds.includes(n.chatId)),
                    activeChatId:
                        state.activeChatId !== null && chatIds.includes(state.activeChatId) ? null : state.activeChatId,
                },
                refresh: false,
            };
        }

        case "member.joined":
            return { patch: {}, refresh: true };

        case "user.online":
        case "user.offline": {
            const user = state.users[event.userId];
            if (!user) return { patch: {}, refresh: true };
            const online = event.event === "user.online";
            return { patch: { users: { ...state.users, [user.id]: { ...user, online } } }, refresh: false };
        }

        default:
            return { patch: {}, refresh: false };
    }
}
