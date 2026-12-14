import type { Channel, Message, RelayEvent, Server, User } from "@/lib/protocol";

/** A message written by the user and not yet confirmed by the server. */
export interface OutgoingMessage {
    /** Sent as message.send's clientId: the server stores the message once, however many times it is sent. */
    clientId: string;
    channelId: number;
    content: string;
    createdAt: string;
    /** "sending": waits for the server (and for the connection); "failed": refused, retried by hand. */
    status: "sending" | "failed";
    error?: string;
}

export interface Notification {
    id: string;
    channelId: number;
    authorId: number;
    preview: string;
    createdAt: string;
}

/** Data part of the app state, updated by replies and server events. */
export interface DataState {
    user: User | null;
    users: Record<number, User>;
    servers: Record<number, Server>;
    channels: Record<number, Channel>;
    /** Loaded message history, by channel id, oldest first. */
    messages: Record<number, Message[]>;
    /** Whether older messages remain on the server, by channel id. */
    hasMore: Record<number, boolean>;
    /** Messages not yet confirmed by the server, by channel id, oldest first. */
    outbox: Record<number, OutgoingMessage[]>;
    unread: Record<number, number>;
    notifications: Notification[];
    activeChannelId: number | null;
}

export const emptyData: DataState = {
    user: null,
    users: {},
    servers: {},
    channels: {},
    messages: {},
    hasMore: {},
    outbox: {},
    unread: {},
    notifications: [],
    activeChannelId: null,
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

/** Merges a page of older messages into a loaded history. */
export function mergeMessages(list: Message[] | undefined, page: Message[]): Message[] {
    return page.reduce((messages, message) => upsertMessage(messages, message), list ?? []);
}

/** Removes a message from the outbox (confirmed, or discarded by the user). */
export function withoutOutgoing(
    outbox: Record<number, OutgoingMessage[]>,
    channelId: number,
    clientId: string,
): Record<number, OutgoingMessage[]> {
    const list = outbox[channelId];
    if (!list?.some((m) => m.clientId === clientId)) return outbox;
    const rest = list.filter((m) => m.clientId !== clientId);
    if (rest.length) return { ...outbox, [channelId]: rest };
    return omit(outbox, channelId);
}

/** Removes the state of deleted channels. */
function withoutChannels(state: DataState, channelIds: number[]): Partial<DataState> {
    return {
        channels: omit(state.channels, ...channelIds),
        messages: omit(state.messages, ...channelIds),
        hasMore: omit(state.hasMore, ...channelIds),
        outbox: omit(state.outbox, ...channelIds),
        unread: omit(state.unread, ...channelIds),
        notifications: state.notifications.filter((n) => !channelIds.includes(n.channelId)),
        activeChannelId:
            state.activeChannelId !== null && channelIds.includes(state.activeChannelId) ? null : state.activeChannelId,
    };
}

/**
 * Applies a server event. Returns the changed part of the state, and whether the client
 * should reload its lists (when the event references something it does not know).
 */
export function applyEvent(state: DataState, event: RelayEvent): { patch: Partial<DataState>; refresh: boolean } {
    switch (event.event) {
        case "message.created":
        case "message.updated": {
            const { message } = event.data;
            const refresh = !state.channels[message.channelId];
            const patch: Partial<DataState> = {};
            // An edit of a message never loaded is ignored; a new message is always kept.
            if (state.messages[message.channelId] || event.event === "message.created")
                patch.messages = {
                    ...state.messages,
                    [message.channelId]: upsertMessage(state.messages[message.channelId], message),
                };

            const fromSomeoneElse = message.authorId !== state.user?.id;
            // Our own message, confirmed by its event before the reply arrived.
            if (!fromSomeoneElse && message.clientId)
                patch.outbox = withoutOutgoing(state.outbox, message.channelId, message.clientId);
            if (event.event === "message.created" && fromSomeoneElse && state.activeChannelId !== message.channelId) {
                patch.unread = { ...state.unread, [message.channelId]: (state.unread[message.channelId] ?? 0) + 1 };
                patch.notifications = [
                    {
                        id: `${message.channelId}:${message.id}`,
                        channelId: message.channelId,
                        authorId: message.authorId,
                        preview: message.content.slice(0, 120),
                        createdAt: message.createdAt,
                    },
                    ...state.notifications,
                ].slice(0, MAX_NOTIFICATIONS);
            }
            return { patch, refresh };
        }

        case "message.deleted": {
            const { channelId, messageId } = event.data;
            const list = state.messages[channelId];
            return {
                patch: {
                    messages: list
                        ? { ...state.messages, [channelId]: list.filter((m) => m.id !== messageId) }
                        : state.messages,
                    notifications: state.notifications.filter((n) => n.id !== `${channelId}:${messageId}`),
                },
                refresh: false,
            };
        }

        case "channel.created": {
            const { channel } = event.data;
            return { patch: { channels: { ...state.channels, [channel.id]: channel } }, refresh: false };
        }

        case "channel.deleted":
            return { patch: withoutChannels(state, [event.data.channelId]), refresh: false };

        case "server.created":
            return {
                patch: {
                    servers: { ...state.servers, [event.data.server.id]: event.data.server },
                    channels: { ...state.channels, ...byId(event.data.channels) },
                },
                refresh: false,
            };

        case "server.deleted": {
            const { serverId } = event.data;
            const channelIds = Object.values(state.channels)
                .filter((channel) => channel.serverId === serverId)
                .map((channel) => channel.id);
            return {
                patch: { ...withoutChannels(state, channelIds), servers: omit(state.servers, serverId) },
                refresh: false,
            };
        }

        case "server.member_joined": {
            const { serverId, userId, role } = event.data;
            const server = state.servers[serverId];
            if (!server || !state.users[userId]) return { patch: {}, refresh: true };
            if (server.members.some((m) => m.userId === userId)) return { patch: {}, refresh: false };

            const channels = { ...state.channels };
            for (const channel of Object.values(state.channels))
                if (channel.serverId === serverId)
                    channels[channel.id] = { ...channel, memberIds: [...channel.memberIds, userId] };
            return {
                patch: {
                    servers: {
                        ...state.servers,
                        [serverId]: { ...server, members: [...server.members, { userId, role }] },
                    },
                    channels,
                },
                refresh: false,
            };
        }

        case "server.member_left": {
            const { serverId, userId } = event.data;
            const server = state.servers[serverId];
            const serverChannels = Object.values(state.channels).filter((channel) => channel.serverId === serverId);
            // We left or were removed: the server and its channels go away.
            if (userId === state.user?.id)
                return {
                    patch: {
                        ...withoutChannels(
                            state,
                            serverChannels.map((channel) => channel.id),
                        ),
                        servers: omit(state.servers, serverId),
                    },
                    refresh: false,
                };
            if (!server) return { patch: {}, refresh: false };
            const channels = { ...state.channels };
            for (const channel of serverChannels)
                channels[channel.id] = { ...channel, memberIds: channel.memberIds.filter((id) => id !== userId) };
            return {
                patch: {
                    servers: {
                        ...state.servers,
                        [serverId]: { ...server, members: server.members.filter((m) => m.userId !== userId) },
                    },
                    channels,
                },
                refresh: false,
            };
        }

        case "server.member_updated": {
            const { serverId, userId, role } = event.data;
            const server = state.servers[serverId];
            if (!server) return { patch: {}, refresh: false };
            return {
                patch: {
                    servers: {
                        ...state.servers,
                        [serverId]: {
                            ...server,
                            members: server.members.map((m) => (m.userId === userId ? { ...m, role } : m)),
                        },
                    },
                },
                refresh: false,
            };
        }

        case "presence.updated": {
            const { userId, online } = event.data;
            const user = state.users[userId];
            if (!user) return { patch: {}, refresh: true };
            const patch: Partial<DataState> = { users: { ...state.users, [userId]: { ...user, online } } };
            return { patch, refresh: false };
        }

        case "user.deleted":
            // Servers and channels lose a member: reload them.
            return { patch: { users: omit(state.users, event.data.userId) }, refresh: true };

        case "user.created":
            return { patch: { users: { ...state.users, [event.data.user.id]: event.data.user } }, refresh: false };

        case "user.updated": {
            const { user } = event.data;
            // Presence has its own event: keep the one already known.
            const known = state.users[user.id];
            const patch: Partial<DataState> = {
                users: { ...state.users, [user.id]: known ? { ...user, online: known.online } : user },
            };
            if (state.user?.id === user.id) patch.user = { ...user, online: state.user.online };
            return { patch, refresh: false };
        }

        default:
            return { patch: {}, refresh: false };
    }
}
