import {
    decodeFrame,
    encodeRequest,
    EVENT_STATUS,
    Opcode,
    RelayError,
    type RelayEvent,
    type ReplyBodies,
} from "./protocol";

export type ConnectionState = "idle" | "connecting" | "authenticating" | "open" | "closed";

type Send = <O extends Opcode>(opcode: O, ...args: (string | number)[]) => Promise<ReplyBodies[O]>;

export interface RelayClientOptions {
    url: string;
    /** Max time to wait for a reply (or for the connection to be ready). */
    requestTimeoutMs?: number;
    minReconnectDelayMs?: number;
    maxReconnectDelayMs?: number;
    /**
     * Runs on every (re)connection before queued requests are sent, e.g. to log in again.
     * Requests must be sent through the given `send`, not through `request`.
     */
    onConnected?: (send: Send) => Promise<void> | void;
    /** Injectable for tests. */
    WebSocketImpl?: typeof WebSocket;
}

interface Pending {
    resolve: (body: Record<string, unknown>) => void;
    reject: (error: RelayError) => void;
    timer: ReturnType<typeof setTimeout>;
}

const OPEN = 1;

/**
 * WebSocket client for the Relay protocol.
 *
 * The server answers every request exactly once and in order, so replies are matched
 * with a FIFO queue. If a reply times out, the queue can no longer be trusted: the socket
 * is closed and every pending request fails, then the client reconnects.
 */
export class RelayClient {
    private ws: WebSocket | null = null;
    private state: ConnectionState = "idle";
    private pending: Pending[] = [];
    private readyWaiters: { resolve: () => void; reject: (e: RelayError) => void }[] = [];
    private eventListeners = new Set<(event: RelayEvent) => void>();
    private stateListeners = new Set<(state: ConnectionState) => void>();
    private reconnectTimer: ReturnType<typeof setTimeout> | null = null;
    private attempts = 0;
    private running = false;

    private readonly timeoutMs: number;
    private readonly minDelay: number;
    private readonly maxDelay: number;
    private readonly WebSocketImpl: typeof WebSocket;

    constructor(private readonly options: RelayClientOptions) {
        this.timeoutMs = options.requestTimeoutMs ?? 10_000;
        this.minDelay = options.minReconnectDelayMs ?? 500;
        this.maxDelay = options.maxReconnectDelayMs ?? 15_000;
        this.WebSocketImpl = options.WebSocketImpl ?? WebSocket;
    }

    get connectionState(): ConnectionState {
        return this.state;
    }

    start(): void {
        if (this.running) return;
        this.running = true;
        this.connect();
    }

    stop(): void {
        this.running = false;
        if (this.reconnectTimer) clearTimeout(this.reconnectTimer);
        this.reconnectTimer = null;
        this.ws?.close();
        this.ws = null;
        this.failAll(new RelayError(0, "client stopped"));
        const waiters = this.readyWaiters;
        this.readyWaiters = [];
        waiters.forEach((w) => w.reject(new RelayError(0, "client stopped")));
        this.setState("idle");
    }

    /** Sends a request once the connection is ready (after `onConnected`). */
    async request<O extends Opcode>(opcode: O, ...args: (string | number)[]): Promise<ReplyBodies[O]> {
        await this.waitReady();
        return this.send(opcode, ...args);
    }

    onEvent(listener: (event: RelayEvent) => void): () => void {
        this.eventListeners.add(listener);
        return () => this.eventListeners.delete(listener);
    }

    onStateChange(listener: (state: ConnectionState) => void): () => void {
        this.stateListeners.add(listener);
        return () => this.stateListeners.delete(listener);
    }

    /** Forces a reconnection (e.g. when the app comes back to the foreground). */
    reconnectNow(): void {
        if (!this.running) return;
        if (this.reconnectTimer) clearTimeout(this.reconnectTimer);
        this.reconnectTimer = null;
        this.attempts = 0;
        if (this.state === "closed") this.connect();
    }

    // ---- internals ----

    private send = <O extends Opcode>(opcode: O, ...args: (string | number)[]): Promise<ReplyBodies[O]> => {
        const ws = this.ws;
        if (!ws || ws.readyState !== OPEN) return Promise.reject(new RelayError(0, "not connected"));

        return new Promise<ReplyBodies[O]>((resolve, reject) => {
            const entry: Pending = {
                resolve: (body) => resolve(body as unknown as ReplyBodies[O]),
                reject,
                timer: setTimeout(() => {
                    // A missing reply desynchronizes the FIFO: start over.
                    this.failAll(new RelayError(0, "request timed out"));
                    ws.close();
                }, this.timeoutMs),
            };
            this.pending.push(entry);
            ws.send(encodeRequest(opcode, args));
        });
    };

    private waitReady(): Promise<void> {
        if (this.state === "open") return Promise.resolve();
        if (!this.running) return Promise.reject(new RelayError(0, "client stopped"));
        return new Promise((resolve, reject) => {
            const waiter = {
                resolve: () => {
                    clearTimeout(timer);
                    resolve();
                },
                reject: (error: RelayError) => {
                    clearTimeout(timer);
                    reject(error);
                },
            };
            const timer = setTimeout(() => {
                this.readyWaiters = this.readyWaiters.filter((w) => w !== waiter);
                reject(new RelayError(0, "server unreachable"));
            }, this.timeoutMs);
            this.readyWaiters.push(waiter);
        });
    }

    private connect(): void {
        this.setState("connecting");
        let ws: WebSocket;
        try {
            ws = new this.WebSocketImpl(this.options.url);
        } catch {
            this.scheduleReconnect();
            return;
        }
        this.ws = ws;

        ws.onopen = async () => {
            if (this.ws !== ws) return;
            this.attempts = 0;
            this.setState("authenticating");
            try {
                await this.options.onConnected?.(this.send);
            } catch {
                // The callback reports its own errors; the connection stays usable.
            }
            if (this.ws !== ws || ws.readyState !== OPEN) return;
            this.setState("open");
            const waiters = this.readyWaiters;
            this.readyWaiters = [];
            waiters.forEach((w) => w.resolve());
        };

        ws.onmessage = (message: MessageEvent) => {
            if (this.ws === ws) this.handleFrame(String(message.data));
        };

        ws.onclose = () => {
            if (this.ws !== ws) return;
            this.ws = null;
            this.failAll(new RelayError(0, "connection lost"));
            this.setState("closed");
            this.scheduleReconnect();
        };

        // Errors are followed by a close event.
        ws.onerror = () => {};
    }

    private handleFrame(frame: string): void {
        let decoded;
        try {
            decoded = decodeFrame(frame);
        } catch {
            return;
        }

        if (decoded.status === EVENT_STATUS) {
            const event = decoded.body as unknown as RelayEvent;
            this.eventListeners.forEach((listener) => listener(event));
            return;
        }

        const entry = this.pending.shift();
        if (!entry) return;
        clearTimeout(entry.timer);
        if (decoded.status < 400) entry.resolve(decoded.body);
        else entry.reject(new RelayError(decoded.status, String(decoded.body.error ?? "request failed")));
    }

    private scheduleReconnect(): void {
        if (!this.running || this.reconnectTimer) return;
        const base = Math.min(this.maxDelay, this.minDelay * 2 ** this.attempts);
        const delay = base / 2 + Math.random() * (base / 2);
        this.attempts++;
        this.reconnectTimer = setTimeout(() => {
            this.reconnectTimer = null;
            if (this.running) this.connect();
        }, delay);
    }

    private failAll(error: RelayError): void {
        const pending = this.pending;
        this.pending = [];
        pending.forEach((entry) => {
            clearTimeout(entry.timer);
            entry.reject(error);
        });
    }

    private setState(state: ConnectionState): void {
        if (this.state === state) return;
        this.state = state;
        this.stateListeners.forEach((listener) => listener(state));
    }
}
