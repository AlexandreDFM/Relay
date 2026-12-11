import { webServerUrl } from "../config";

const page = (protocol: string, host: string) => ({ protocol, host, hostname: host.split(":")[0] ?? host });

describe("webServerUrl", () => {
    it("resolves a path against the page, keeping the port", () => {
        expect(webServerUrl("/ws", page("http:", "localhost:3000"))).toBe("ws://localhost:3000/ws");
    });

    it("uses wss when the page is served over https", () => {
        expect(webServerUrl("/ws", page("https:", "relay.example.com"))).toBe("wss://relay.example.com/ws");
    });

    it("keeps an absolute URL", () => {
        expect(webServerUrl("wss://chat.example.com", page("http:", "localhost:3000"))).toBe("wss://chat.example.com");
    });

    it("falls back to port 8080 of the page's host", () => {
        expect(webServerUrl(undefined, page("http:", "192.168.1.20:8081"))).toBe("ws://192.168.1.20:8080");
        expect(webServerUrl(undefined, page("https:", "relay.example.com"))).toBe("wss://relay.example.com:8080");
    });
});
