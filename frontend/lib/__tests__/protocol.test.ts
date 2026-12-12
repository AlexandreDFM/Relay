import { channelDisplayName, decodeFrame, encodeRequest, parseDate, userDisplayName, type Channel } from "../protocol";

describe("protocol", () => {
    it("encodes requests as JSON with an id", () => {
        expect(JSON.parse(encodeRequest("c1", "message.send", { channelId: 1, content: "a\r\nb - c" }))).toEqual({
            id: "c1",
            type: "message.send",
            payload: { channelId: 1, content: "a\r\nb - c" },
        });
    });

    it("decodes replies, errors and events", () => {
        expect(decodeFrame('{"id":"c1","ok":true,"data":{"n":1}}')).toEqual({
            kind: "reply",
            id: "c1",
            ok: true,
            data: { n: 1 },
        });
        expect(decodeFrame('{"id":null,"ok":false,"error":{"code":"BAD_REQUEST","message":"bad"}}')).toEqual({
            kind: "reply",
            id: null,
            ok: false,
            error: { code: "BAD_REQUEST", message: "bad" },
        });
        expect(decodeFrame('{"event":"user.created","data":{"user":{"id":4}}}')).toEqual({
            kind: "event",
            event: { event: "user.created", data: { user: { id: 4 } } },
        });
        expect(() => decodeFrame("[]")).toThrow();
        expect(() => decodeFrame('{"id":"x"}')).toThrow();
        expect(() => decodeFrame("not json")).toThrow();
    });

    it("parses UTC dates and imported local dates", () => {
        expect(parseDate("2026-12-10T14:41:00Z").toISOString()).toBe("2026-12-10T14:41:00.000Z");
        expect(parseDate("2024-11-03 21:15:08").getHours()).toBe(21);
        expect(parseDate("2024-11-03T21:15:08").getMinutes()).toBe(15);
    });

    it("names channels after their server, or the other members of a DM", () => {
        const users = { 0: { id: 0, name: "Bob", online: true }, 1: { id: 1, name: "Bill", online: false } };
        const servers = { 5: { id: 5, name: "Team", ownerId: 0, createdAt: "", members: [] } };
        const base: Channel = {
            id: 1,
            serverId: 5,
            kind: "text",
            name: "general",
            position: 0,
            createdAt: "",
            memberIds: [0, 1],
        };
        expect(channelDisplayName(base, 0, users, servers)).toBe("Team · #general");
        expect(channelDisplayName({ ...base, serverId: null, kind: "dm", name: "" }, 0, users, servers)).toBe("Bill");
        expect(channelDisplayName({ ...base, serverId: null, kind: "dm", name: "Trip" }, 0, users, servers)).toBe(
            "Trip",
        );
        expect(
            channelDisplayName({ ...base, serverId: null, kind: "dm", name: "", memberIds: [0, 9] }, 0, users, servers),
        ).toBe("#9");
        const named = { ...users, 1: { ...users[1], displayName: "Bill B." } };
        expect(channelDisplayName({ ...base, serverId: null, kind: "dm", name: "" }, 0, named, servers)).toBe(
            "Bill B.",
        );
    });

    it("shows the display name, or the account name without one", () => {
        expect(userDisplayName({ name: "bill", displayName: "Bill B." })).toBe("Bill B.");
        expect(userDisplayName({ name: "bill", displayName: null })).toBe("bill");
        expect(userDisplayName({ name: "bill", displayName: "  " })).toBe("bill");
    });
});
