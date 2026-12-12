/** In-memory WebSocket driven by the test. */
export class FakeSocket {
    static instances: FakeSocket[] = [];
    readyState = 0;
    sent: string[] = [];
    onopen: (() => void) | null = null;
    onmessage: ((event: { data: string }) => void) | null = null;
    onclose: (() => void) | null = null;
    onerror: (() => void) | null = null;

    constructor(readonly url: string) {
        FakeSocket.instances.push(this);
    }

    send(frame: string) {
        this.sent.push(frame);
    }

    close() {
        if (this.readyState === 3) return;
        this.readyState = 3;
        this.onclose?.();
    }

    // test helpers
    open() {
        this.readyState = 1;
        this.onopen?.();
    }

    receive(frame: string) {
        this.onmessage?.({ data: frame });
    }

    /** Last request sent, parsed. */
    lastRequest(): { id: string; type: string; payload: Record<string, unknown> } {
        return JSON.parse(this.sent.at(-1) ?? "{}");
    }

    reply(id: string, data: object = {}) {
        this.receive(JSON.stringify({ id, ok: true, data }));
    }

    fail(id: string, code: string, message = "failed") {
        this.receive(JSON.stringify({ id, ok: false, error: { code, message } }));
    }
}
