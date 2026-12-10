import { create } from "zustand";

import { resolveServerUrl } from "@/lib/config";
import { NO_SERVER, Opcode, RelayError, type Message } from "@/lib/protocol";
import { RelayClient, type ConnectionState } from "@/lib/relayClient";
import { clearCredentials, loadCredentials, saveCredentials, type Credentials } from "@/lib/storage";

import { applyEvent, byId, emptyData, upsertMessage, type DataState } from "./reducers";

const HISTORY_LIMIT = 200;

interface RelayState extends DataState {
    serverUrl: string;
    connection: ConnectionState;
    /** True once stored credentials have been read. */
    hydrated: boolean;
    /** Set when an automatic login fails (password changed, account removed…). */
    sessionExpired: boolean;

    hydrate: () => Promise<void>;
    login: (name: string, password: string, remember: boolean) => Promise<void>;
    register: (name: string, password: string, remember: boolean) => Promise<void>;
    logout: () => Promise<void>;
    refresh: () => Promise<void>;
    loadMessages: (chatId: number) => Promise<void>;
    sendMessage: (chatId: number, content: string) => Promise<Message>;
    editMessage: (chatId: number, messageId: number, content: string) => Promise<Message>;
    setActiveChat: (chatId: number | null) => void;
    clearNotifications: () => void;
}

/** Credentials of the current session, kept in memory to log in again after a reconnection. */
let session: Credentials | null = null;

const serverUrl = resolveServerUrl();

export const client = new RelayClient({
    url: serverUrl,
    onConnected: async (send) => {
        if (!session) return;
        try {
            const { user } = await send(Opcode.Login, session.name, session.password);
            useRelay.setState({ user, sessionExpired: false });
        } catch (error) {
            if (error instanceof RelayError && error.status === 401) {
                session = null;
                await clearCredentials();
                useRelay.setState({ ...emptyData, sessionExpired: true });
            }
        }
    },
});

export const useRelay = create<RelayState>((set, get) => ({
    ...emptyData,
    serverUrl,
    connection: client.connectionState,
    hydrated: false,
    sessionExpired: false,

    hydrate: async () => {
        const stored = await loadCredentials();
        if (stored) {
            session = { name: stored.name, password: stored.password };
            // Optimistic: show the app right away, the login happens when the socket opens.
            if (stored.user) set({ user: stored.user });
        }
        client.start();
        set({ hydrated: true });
    },

    login: async (name, password, remember) => {
        const { user } = await client.request(Opcode.Login, name, password);
        session = { name, password };
        if (remember) await saveCredentials({ name, password, user });
        set({ ...emptyData, user, sessionExpired: false });
        void get().refresh();
    },

    register: async (name, password, remember) => {
        await client.request(Opcode.Register, name, password);
        await get().login(name, password, remember);
    },

    logout: async () => {
        session = null;
        await clearCredentials();
        set({ ...emptyData });
        try {
            await client.request(Opcode.Logout);
        } catch {
            // Already disconnected: the server dropped the session anyway.
        }
    },

    refresh: async () => {
        if (!get().user) return;
        const [{ users }, { servers }, { chats }] = await Promise.all([
            client.request(Opcode.ListUsers),
            client.request(Opcode.ListServers),
            client.request(Opcode.ListChats),
        ]);
        set({ users: byId(users), servers: byId(servers), chats: byId(chats) });

        // Reload the open conversation, messages may have been missed while offline.
        const active = get().activeChatId;
        if (active !== null && get().chats[active]) void get().loadMessages(active);
    },

    loadMessages: async (chatId) => {
        const chat = get().chats[chatId];
        const serverId = chat?.serverId ?? NO_SERVER;
        const { messages } = await client.request(Opcode.ListMessages, serverId, chatId, HISTORY_LIMIT);
        set((state) => ({ messages: { ...state.messages, [chatId]: messages } }));
    },

    sendMessage: async (chatId, content) => {
        const chat = get().chats[chatId];
        if (!chat) throw new RelayError(404, "chat not found");
        const { message } = await client.request(Opcode.SendMessage, chat.serverId, chatId, content);
        set((state) => ({ messages: { ...state.messages, [chatId]: upsertMessage(state.messages[chatId], message) } }));
        return message;
    },

    editMessage: async (chatId, messageId, content) => {
        const chat = get().chats[chatId];
        if (!chat) throw new RelayError(404, "chat not found");
        const { message } = await client.request(Opcode.EditMessage, chat.serverId, chatId, messageId, content);
        set((state) => ({ messages: { ...state.messages, [chatId]: upsertMessage(state.messages[chatId], message) } }));
        return message;
    },

    setActiveChat: (chatId) => {
        set((state) => {
            if (chatId === null) return { activeChatId: null };
            const unread = { ...state.unread };
            delete unread[chatId];
            return {
                activeChatId: chatId,
                unread,
                notifications: state.notifications.filter((n) => n.chatId !== chatId),
            };
        });
    },

    clearNotifications: () => set({ notifications: [] }),
}));

client.onStateChange((connection) => {
    useRelay.setState({ connection });
    if (connection === "open" && useRelay.getState().user)
        void useRelay
            .getState()
            .refresh()
            .catch(() => {});
});

client.onEvent((event) => {
    const { patch, refresh } = applyEvent(useRelay.getState(), event);
    useRelay.setState(patch);
    if (refresh)
        void useRelay
            .getState()
            .refresh()
            .catch(() => {});
});
