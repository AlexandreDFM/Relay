import { chatDisplayName, decodeFrame, encodeRequest, NO_SERVER, Opcode, parseDate, type Chat } from "../protocol";

describe("protocol helpers", () => {
    it("encodes requests", () => {
        expect(encodeRequest(Opcode.ListUsers, [])).toBe("14");
        expect(encodeRequest(Opcode.EditMessage, [0, 7, 3, "hi"])).toBe("6\r0\r7\r3\rhi");
    });

    it("decodes replies whose JSON contains spaces and dashes", () => {
        expect(decodeFrame('200 {"message":{"content":"a - b / c"}}')).toEqual({
            status: 200,
            body: { message: { content: "a - b / c" } },
        });
        expect(() => decodeFrame("oops")).toThrow();
    });

    it("parses ISO dates and legacy dates", () => {
        expect(parseDate("2026-12-10T14:41:00Z").toISOString()).toBe("2026-12-10T14:41:00.000Z");
        expect(Number.isNaN(parseDate("2024-11-22 04:31:50").getTime())).toBe(false);
    });

    it("names private chats after the other members", () => {
        const chat: Chat = { id: 1, name: "private", invite: "x", owner: 0, members: [0, 1], serverId: NO_SERVER };
        const users = { 0: { id: 0, name: "Bob", online: true }, 1: { id: 1, name: "Bill", online: false } };
        expect(chatDisplayName(chat, 0, users, {})).toBe("Bill");

        const channel: Chat = { ...chat, id: 2, name: "general", serverId: 5 };
        const servers = { 5: { id: 5, name: "Team", invite: "y", owner: 0, members: [0], chats: [2] } };
        expect(chatDisplayName(channel, 0, users, servers)).toBe("Team · #general");
    });
});
