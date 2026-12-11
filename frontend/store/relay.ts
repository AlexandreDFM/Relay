import { Platform } from "react-native";
import { create } from "zustand";

import { resolveServerUrl } from "@/lib/config";
import { RelayError, type Channel, type Invite, type Message, type RelayEvent, type Server } from "@/lib/protocol";
import { RelayClient, type ConnectionState } from "@/lib/relayClient";
import { clearSession, loadSession, saveSession } from "@/lib/storage";

import { applyEvent, byId, emptyData, mergeMessages, upsertMessage, type DataState } from "./reducers";

export const PAGE_SIZE = 50;

interface RelayState extends DataState {
    serverUrl: string;
    connection: ConnectionState;
    /** True once the stored session has been read. */
    hydrated: boolean;
    /** Set when the stored session is refused (expired, revoked or account removed). */
    sessionExpired: boolean;

    hydrate: () => Promise<void>;
    login: (name: string, password: string, remember: boolean) => Promise<void>;
    register: (name: string, password: string, remember: boolean) => Promise<void>;
    logout: () => Promise<void>;
    refresh: () => Promise<void>;
    /** Loads the latest page of a channel (replaces what was loaded). */
    loadMessages: (channelId: number) => Promise<void>;
    /** Loads the page before the oldest loaded message. */
    loadOlderMessages: (channelId: number) => Promise<void>;
    sendMessage: (channelId: number, content: string) => Promise<Message>;
    editMessage: (messageId: number, content: string) => Promise<Message>;
    deleteMessage: (channelId: number, messageId: number) => Promise<void>;
    /** Opens (or creates) the direct conversation with a user and returns its channel. */
    openDirectMessage: (userId: number) => Promise<Channel>;
    /** Creates a server (with its general channel) and returns it. */
    createServer: (name: string) => Promise<Server>;
    /** Joins a server with an invite code and returns it. */
    joinServer: (code: string) => Promise<Server>;
    createInvite: (serverId: number) => Promise<Invite>;
    createChannel: (serverId: number, name: string) => Promise<Channel>;
    deleteChannel: (channel: Channel) => Promise<void>;
    deleteServer: (serverId: number) => Promise<void>;
    leaveServer: (serverId: number) => Promise<void>;
    removeMember: (serverId: number, userId: number) => Promise<void>;
    setRole: (serverId: number, userId: number, role: "admin" | "member") => Promise<void>;
    setActiveChannel: (channelId: number | null) => void;
    clearNotifications: () => void;
}

/** Session token of the current session, kept in memory to resume after a reconnection. */
let token: string | null = null;
const olderLoads = new Set<number>();

const serverUrl = resolveServerUrl();

/**
 * Applies the event that other sessions receive for a change made here: the server does not send
 * it back to the session that made the change.
 */
function applyOwn(event: RelayEvent): void {
    useRelay.setState((state) => applyEvent(state, event).patch);
}

export const client = new RelayClient({
    url: serverUrl,
    onConnected: async (send) => {
        if (!token) return;
        try {
            const { user } = await send("auth.resume", { token });
            useRelay.setState({ user, sessionExpired: false });
        } catch (error) {
            if (error instanceof RelayError && error.code === "UNAUTHORIZED") {
                token = null;
                await clearSession();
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
        const stored = await loadSession();
        if (stored) {
            token = stored.token;
            // Optimistic: show the app right away, the session resumes when the socket opens.
            if (stored.user) set({ user: stored.user });
        }
        client.start();
        set({ hydrated: true });
    },

    login: async (name, password, remember) => {
        const result = await client.request("auth.login", { name, password, device: Platform.OS });
        token = result.token;
        if (remember) await saveSession({ token: result.token, user: result.user });
        else await clearSession();
        set({ ...emptyData, user: result.user, sessionExpired: false });
        void get()
            .refresh()
            .catch(() => {});
    },

    register: async (name, password, remember) => {
        await client.request("auth.register", { name, password });
        await get().login(name, password, remember);
    },

    logout: async () => {
        try {
            // Revokes the token on the server.
            if (token) await client.request("auth.logout", {});
        } catch {
            // Offline: the token stays valid until it expires, but it is forgotten here.
        }
        token = null;
        await clearSession();
        set({ ...emptyData });
    },

    refresh: async () => {
        if (!get().user) return;
        const [{ users }, { servers }, { channels }] = await Promise.all([
            client.request("user.list", {}),
            client.request("server.list", {}),
            client.request("channel.list", {}),
        ]);
        set({ users: byId(users), servers: byId(servers), channels: byId(channels) });

        // Reload the open conversation: messages may have been missed while offline.
        const active = get().activeChannelId;
        if (active !== null && get().channels[active]) void get().loadMessages(active);
    },

    loadMessages: async (channelId) => {
        const { messages, hasMore } = await client.request("message.list", { channelId, limit: PAGE_SIZE });
        set((state) => ({
            messages: { ...state.messages, [channelId]: messages },
            hasMore: { ...state.hasMore, [channelId]: hasMore },
        }));
    },

    loadOlderMessages: async (channelId) => {
        const loaded = get().messages[channelId];
        if (!loaded?.length || !get().hasMore[channelId] || olderLoads.has(channelId)) return;
        olderLoads.add(channelId);
        try {
            const { messages, hasMore } = await client.request("message.list", {
                channelId,
                before: loaded[0].id,
                limit: PAGE_SIZE,
            });
            set((state) => ({
                messages: { ...state.messages, [channelId]: mergeMessages(state.messages[channelId], messages) },
                hasMore: { ...state.hasMore, [channelId]: hasMore },
            }));
        } finally {
            olderLoads.delete(channelId);
        }
    },

    sendMessage: async (channelId, content) => {
        const { message } = await client.request("message.send", { channelId, content });
        set((state) => ({
            messages: { ...state.messages, [channelId]: upsertMessage(state.messages[channelId], message) },
        }));
        return message;
    },

    editMessage: async (messageId, content) => {
        const { message } = await client.request("message.edit", { messageId, content });
        set((state) => ({
            messages: {
                ...state.messages,
                [message.channelId]: upsertMessage(state.messages[message.channelId], message),
            },
        }));
        return message;
    },

    deleteMessage: async (channelId, messageId) => {
        await client.request("message.delete", { messageId });
        set((state) => ({
            messages: {
                ...state.messages,
                [channelId]: (state.messages[channelId] ?? []).filter((m) => m.id !== messageId),
            },
        }));
    },

    createServer: async (name) => {
        const { server, channels } = await client.request("server.create", { name });
        applyOwn({ event: "server.created", data: { server, channels } });
        return server;
    },

    joinServer: async (code) => {
        const { server, channels } = await client.request("invite.accept", { code });
        applyOwn({ event: "server.created", data: { server, channels } });
        return server;
    },

    createInvite: async (serverId) => (await client.request("invite.create", { serverId })).invite,

    createChannel: async (serverId, name) => {
        const { channel } = await client.request("channel.create", { serverId, name });
        applyOwn({ event: "channel.created", data: { channel } });
        return channel;
    },

    deleteChannel: async (channel) => {
        await client.request("channel.delete", { channelId: channel.id });
        applyOwn({ event: "channel.deleted", data: { channelId: channel.id, serverId: channel.serverId } });
    },

    deleteServer: async (serverId) => {
        await client.request("server.delete", { serverId });
        applyOwn({ event: "server.deleted", data: { serverId } });
    },

    leaveServer: async (serverId) => {
        await client.request("server.leave", { serverId });
        const me = get().user;
        if (me) applyOwn({ event: "server.member_left", data: { serverId, userId: me.id } });
    },

    removeMember: async (serverId, userId) => {
        await client.request("member.remove", { serverId, userId });
        applyOwn({ event: "server.member_left", data: { serverId, userId } });
    },

    setRole: async (serverId, userId, role) => {
        await client.request("member.setRole", { serverId, userId, role });
        applyOwn({ event: "server.member_updated", data: { serverId, userId, role } });
    },

    openDirectMessage: async (userId) => {
        const { channel } = await client.request("dm.open", { userIds: [userId] });
        set((state) => ({ channels: { ...state.channels, [channel.id]: channel } }));
        return channel;
    },

    setActiveChannel: (channelId) => {
        set((state) => {
            if (channelId === null) return { activeChannelId: null };
            const unread = { ...state.unread };
            delete unread[channelId];
            return {
                activeChannelId: channelId,
                unread,
                notifications: state.notifications.filter((n) => n.channelId !== channelId),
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
