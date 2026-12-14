/**
 * Relay WebSocket protocol v2 — mirrors docs/protocol.md.
 *
 * Request: {"id", "type", "payload"}   Reply: {"id", "ok", "data" | "error"}   Event: {"event", "data"}
 */

export const PROTOCOL_VERSION = 2;

export interface User {
    id: number;
    /** Account name, used to log in; unique. */
    name: string;
    /** Profile, chosen by the user (null when not set). */
    displayName?: string | null;
    /** Profile picture, as a data URL. */
    avatar?: string | null;
    statusText?: string | null;
    online: boolean;
}

/** A change of profile: an absent field stays as it is, null removes it. */
export interface ProfileChange {
    displayName?: string | null;
    avatar?: string | null;
    statusText?: string | null;
}

export type Role = "owner" | "admin" | "member";

export interface Member {
    userId: number;
    role: Role;
}

export interface Server {
    id: number;
    name: string;
    ownerId: number;
    createdAt: string;
    members: Member[];
}

export type ChannelKind = "text" | "voice" | "dm";

export interface Channel {
    id: number;
    /** null for direct messages. */
    serverId: number | null;
    kind: ChannelKind;
    name: string;
    position: number;
    createdAt: string;
    /** Users who can read the channel. */
    memberIds: number[];
}

export interface Message {
    id: number;
    channelId: number;
    authorId: number;
    content: string;
    createdAt: string;
    editedAt: string | null;
    /** Id chosen by the sender (see message.send), when it gave one. */
    clientId?: string;
}

export interface Invite {
    code: string;
    serverId: number;
    createdBy: number;
    createdAt: string;
    expiresAt: string | null;
    maxUses: number | null;
    uses: number;
}

/** An open session of the current user (one per signed-in device). */
export interface Session {
    id: string;
    device: string | null;
    createdAt: string;
    lastSeenAt: string;
    /** The session of this connection. */
    current: boolean;
}

type Empty = Record<string, never>;

/** Every command: its payload and the data of a successful reply. */
export interface Commands {
    "auth.register": { payload: { name: string; password: string }; data: { user: User } };
    "auth.login": {
        payload: { name: string; password: string; device?: string };
        data: { user: User; token: string; expiresAt: string };
    };
    "auth.resume": { payload: { token: string }; data: { user: User; expiresAt: string } };
    "auth.logout": { payload: Empty; data: Empty };
    "auth.password": { payload: { currentPassword: string; newPassword: string }; data: Empty };
    "auth.delete": { payload: { password: string }; data: Empty };
    "session.list": { payload: Empty; data: { sessions: Session[] } };
    "session.revoke": { payload: { sessionId: string }; data: Empty };
    "user.list": { payload: Empty; data: { users: User[] } };
    "user.update": { payload: ProfileChange; data: { user: User } };
    "server.list": { payload: Empty; data: { servers: Server[] } };
    "server.create": { payload: { name: string }; data: { server: Server; channels: Channel[] } };
    "server.delete": { payload: { serverId: number }; data: Empty };
    "invite.create": {
        payload: { serverId: number; expiresInSeconds?: number; maxUses?: number };
        data: { invite: Invite };
    };
    "invite.accept": { payload: { code: string }; data: { server: Server; channels: Channel[] } };
    "server.leave": { payload: { serverId: number }; data: Empty };
    "member.remove": { payload: { serverId: number; userId: number }; data: Empty };
    "member.setRole": { payload: { serverId: number; userId: number; role: "admin" | "member" }; data: Empty };
    "channel.list": { payload: Empty; data: { channels: Channel[] } };
    "channel.create": { payload: { serverId: number; name: string }; data: { channel: Channel } };
    "channel.delete": { payload: { channelId: number }; data: Empty };
    "dm.open": { payload: { userIds: number[] }; data: { channel: Channel; created: boolean } };
    "message.list": {
        payload: { channelId: number; before?: number; limit?: number };
        data: { messages: Message[]; hasMore: boolean };
    };
    "message.send": {
        payload: { channelId: number; content: string; clientId?: string };
        data: { message: Message };
    };
    "message.edit": { payload: { messageId: number; content: string }; data: { message: Message } };
    "message.delete": { payload: { messageId: number }; data: Empty };
}

export type RequestType = keyof Commands;
export type Payload<T extends RequestType> = Commands[T]["payload"];
export type ReplyData<T extends RequestType> = Commands[T]["data"];

export type RelayEvent =
    | { event: "presence.updated"; data: { userId: number; online: boolean } }
    | { event: "user.created" | "user.updated"; data: { user: User } }
    | { event: "user.deleted"; data: { userId: number } }
    | { event: "server.created"; data: { server: Server; channels: Channel[] } }
    | { event: "server.deleted"; data: { serverId: number } }
    | { event: "server.member_joined"; data: { serverId: number; userId: number; role: Role } }
    | { event: "server.member_left"; data: { serverId: number; userId: number } }
    | { event: "server.member_updated"; data: { serverId: number; userId: number; role: Role } }
    | { event: "channel.created"; data: { channel: Channel } }
    | { event: "channel.deleted"; data: { channelId: number; serverId: number | null } }
    | { event: "message.created" | "message.updated"; data: { message: Message } }
    | { event: "message.deleted"; data: { channelId: number; messageId: number } };

export type ErrorCode =
    | "BAD_REQUEST"
    | "UNAUTHORIZED"
    | "FORBIDDEN"
    | "NOT_FOUND"
    | "CONFLICT"
    | "RATE_LIMITED"
    | "INTERNAL"
    /** Raised by the client: no connection, timeout. */
    | "NETWORK";

/** Error returned by the server, or raised by the client (code NETWORK). */
export class RelayError extends Error {
    constructor(
        readonly code: ErrorCode,
        message: string,
    ) {
        super(message);
        this.name = "RelayError";
    }
}

export function encodeRequest(id: string, type: RequestType, payload: object): string {
    return JSON.stringify({ id, type, payload });
}

export type Incoming =
    | { kind: "reply"; id: string | null; ok: true; data: Record<string, unknown> }
    | { kind: "reply"; id: string | null; ok: false; error: { code: ErrorCode; message: string } }
    | { kind: "event"; event: RelayEvent };

/** Parses a server frame. Throws on a malformed frame. */
export function decodeFrame(frame: string): Incoming {
    const value: unknown = JSON.parse(frame);
    if (typeof value !== "object" || value === null || Array.isArray(value))
        throw new Error(`Malformed frame: ${frame.slice(0, 40)}`);
    const object = value as Record<string, unknown>;

    if (typeof object.event === "string") return { kind: "event", event: object as unknown as RelayEvent };

    const id = typeof object.id === "string" ? object.id : null;
    if (object.ok === true)
        return { kind: "reply", id, ok: true, data: (object.data ?? {}) as Record<string, unknown> };
    if (object.ok === false) {
        const error = (object.error ?? {}) as { code?: ErrorCode; message?: string };
        return {
            kind: "reply",
            id,
            ok: false,
            error: { code: error.code ?? "INTERNAL", message: error.message ?? "request failed" },
        };
    }
    throw new Error(`Malformed frame: ${frame.slice(0, 40)}`);
}

/** Parses ISO 8601 dates, including imported ones without a time zone (local time). */
export function parseDate(value: string): Date {
    return new Date(value.length === 19 && value[10] === " " ? value.replace(" ", "T") : value);
}

/** Name shown for a user: the display name they chose, or their account name. */
export function userDisplayName(user: Pick<User, "name" | "displayName">): string {
    return user.displayName?.trim() || user.name;
}

/** Human name of a channel: direct messages are named after the other members. */
export function channelDisplayName(
    channel: Channel,
    me: number | undefined,
    users: Record<number, User | undefined>,
    servers: Record<number, Server | undefined>,
): string {
    if (channel.serverId !== null) {
        const server = servers[channel.serverId];
        return server ? `${server.name} · #${channel.name}` : `#${channel.name}`;
    }
    if (channel.name) return channel.name;
    const others = channel.memberIds
        .filter((id) => id !== me)
        .map((id) => {
            const user = users[id];
            return user ? userDisplayName(user) : `#${id}`;
        });
    return others.length > 0 ? others.join(", ") : "—";
}
