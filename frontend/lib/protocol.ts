/**
 * Relay WebSocket protocol v1.1 — mirrors docs/protocol.md.
 *
 * Request: "<opcode>\r<arg1>\r<arg2>..."   Reply: "<status> <json>"   Event: "600 <json>"
 */

export const NO_SERVER = -1;

export enum Opcode {
    Login = 0,
    Logout = 1,
    Register = 2,
    SendMessage = 3,
    ListChats = 4,
    ListServers = 5,
    EditMessage = 6,
    ListMessages = 7,
    CreateServer = 8,
    CreateChat = 9,
    DeleteServer = 10,
    DeleteChat = 11,
    JoinServer = 12,
    JoinChat = 13,
    ListUsers = 14,
}

export const EVENT_STATUS = 600;

export interface User {
    id: number;
    name: string;
    online: boolean;
}

export interface Server {
    id: number;
    name: string;
    invite: string;
    owner: number;
    members: number[];
    chats: number[];
}

export interface Chat {
    id: number;
    name: string;
    invite: string;
    owner: number;
    members: number[];
    /** NO_SERVER (-1) for a private chat. */
    serverId: number;
}

export interface Message {
    id: number;
    chatId: number;
    authorId: number;
    content: string;
    createdAt: string;
    editedAt: string | null;
}

export type RelayEvent =
    | { event: "message.created" | "message.updated"; serverId: number; chatId: number; message: Message }
    | { event: "chat.created"; chat: Chat }
    | { event: "chat.deleted"; serverId: number; chatId: number }
    | { event: "server.deleted"; serverId: number }
    | { event: "member.joined"; serverId: number; chatId?: number; userId: number }
    | { event: "user.online" | "user.offline"; userId: number };

/** Reply bodies, by opcode. */
export interface ReplyBodies {
    [Opcode.Login]: { user: User };
    [Opcode.Logout]: Record<string, never>;
    [Opcode.Register]: { user: User };
    [Opcode.SendMessage]: { message: Message };
    [Opcode.ListChats]: { chats: Chat[] };
    [Opcode.ListServers]: { servers: Server[] };
    [Opcode.EditMessage]: { message: Message };
    [Opcode.ListMessages]: { messages: Message[] };
    [Opcode.CreateServer]: { server: Server };
    [Opcode.CreateChat]: { chat: Chat };
    [Opcode.DeleteServer]: { serverId: number };
    [Opcode.DeleteChat]: { serverId: number; chatId: number };
    [Opcode.JoinServer]: { server: Server };
    [Opcode.JoinChat]: { chat: Chat };
    [Opcode.ListUsers]: { users: User[] };
}

/** Error returned by the server (status >= 400) or raised by the client. */
export class RelayError extends Error {
    constructor(
        readonly status: number,
        message: string,
    ) {
        super(message);
        this.name = "RelayError";
    }
}

export function encodeRequest(opcode: Opcode, args: readonly (string | number)[]): string {
    return [String(opcode), ...args.map(String)].join("\r");
}

export interface Frame {
    status: number;
    body: Record<string, unknown>;
}

/** Splits "<status> <json>". Throws on a malformed frame. */
export function decodeFrame(frame: string): Frame {
    const space = frame.indexOf(" ");
    const status = Number(space < 0 ? frame : frame.slice(0, space));
    if (!Number.isInteger(status)) throw new Error(`Malformed frame: ${frame.slice(0, 40)}`);
    const body = space < 0 ? {} : JSON.parse(frame.slice(space + 1));
    return { status, body };
}

/** Parses ISO 8601 dates, including legacy ones without a time zone (local time). */
export function parseDate(value: string): Date {
    return new Date(value.length === 19 && value[10] === " " ? value.replace(" ", "T") : value);
}

/** Human name of a chat: private chats are named after the other members. */
export function chatDisplayName(
    chat: Chat,
    me: number | undefined,
    users: Record<number, User | undefined>,
    servers: Record<number, Server | undefined>,
): string {
    if (chat.serverId !== NO_SERVER) {
        const server = servers[chat.serverId];
        return server ? `${server.name} · #${chat.name}` : `#${chat.name}`;
    }
    const others = chat.members.filter((id) => id !== me).map((id) => users[id]?.name ?? `#${id}`);
    if (chat.name && chat.name !== "private") return chat.name;
    return others.length > 0 ? others.join(", ") : chat.name;
}
