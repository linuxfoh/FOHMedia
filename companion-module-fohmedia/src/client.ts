import WebSocket from 'ws'

export type ConnectionState = 'disconnected' | 'connecting' | 'authenticating' | 'connected' | 'auth_failed'

export interface ClientCallbacks {
	onConnectionState: (state: ConnectionState, detail?: string) => void
	onEvent: (eventName: string, data: Record<string, unknown>) => void
	onLog: (level: 'debug' | 'info' | 'warn' | 'error', message: string) => void
}

interface PendingRequest {
	resolve: (resp: Record<string, unknown>) => void
	reject: (err: Error) => void
	timer: NodeJS.Timeout
}

export class FohMediaClient {
	private ws: WebSocket | null = null
	private host = '127.0.0.1'
	private port = 8091
	private authToken = ''
	private reconnectIntervalMs = 3000
	private shouldReconnect = false
	private reconnectTimer: NodeJS.Timeout | null = null
	private pingTimer: NodeJS.Timeout | null = null
	private reqCounter = 0
	private pending = new Map<string, PendingRequest>()
	private callbacks: ClientCallbacks

	constructor(callbacks: ClientCallbacks) {
		this.callbacks = callbacks
	}

	public connect(host: string, port: number, authToken: string, reconnectIntervalMs: number): void {
		this.disconnect()
		this.host = host.trim() || '127.0.0.1'
		this.port = port || 8091
		this.authToken = authToken.trim()
		this.reconnectIntervalMs = Math.max(500, reconnectIntervalMs || 3000)
		this.shouldReconnect = true
		this.openSocket()
	}

	public disconnect(): void {
		this.shouldReconnect = false
		this.clearTimers()
		this.rejectAllPending(new Error('Disconnected'))
		if (this.ws) {
			try {
				this.ws.removeAllListeners()
				this.ws.close()
			} catch {
				// ignore close errors
			}
			this.ws = null
		}
		this.callbacks.onConnectionState('disconnected')
	}

	public isConnected(): boolean {
		return this.ws !== null && this.ws.readyState === WebSocket.OPEN
	}

	public async sendCommand(
		cmd: string,
		params: Record<string, unknown> = {},
		timeoutMs = 5000,
	): Promise<Record<string, unknown>> {
		if (!this.ws || this.ws.readyState !== WebSocket.OPEN) {
			throw new Error('Not connected to FOHMedia Control Server')
		}

		const id = `cmp-${++this.reqCounter}`
		const payload = JSON.stringify({ id, cmd, params })

		return new Promise<Record<string, unknown>>((resolve, reject) => {
			const timer = setTimeout(() => {
				this.pending.delete(id)
				reject(new Error(`Command '${cmd}' timed out`))
			}, timeoutMs)

			this.pending.set(id, { resolve, reject, timer })
			this.ws?.send(payload, (err) => {
				if (err) {
					clearTimeout(timer)
					this.pending.delete(id)
					reject(err)
				}
			})
		})
	}

	private openSocket(): void {
		this.clearTimers()
		const url = `ws://${this.host}:${this.port}/ws`
		this.callbacks.onConnectionState('connecting', url)
		this.callbacks.onLog('debug', `Connecting to ${url}`)

		const headers: Record<string, string> = {}
		if (this.authToken) {
			headers['Authorization'] = `Bearer ${this.authToken}`
		}

		const ws = new WebSocket(url, { headers, handshakeTimeout: 5000 })
		this.ws = ws

		ws.on('open', () => {
			this.callbacks.onLog('info', `WebSocket open to ${url}`)
			this.pingTimer = setInterval(() => {
				if (ws.readyState === WebSocket.OPEN) {
					ws.send(JSON.stringify({ type: 'ping' }))
				}
			}, 15000)
		})

		ws.on('message', (raw) => {
			let msg: Record<string, unknown>
			try {
				msg = JSON.parse(raw.toString('utf8')) as Record<string, unknown>
			} catch {
				return
			}

			const type = String(msg.type ?? '')
			if (type === 'hello') {
				this.callbacks.onConnectionState('connected')
				return
			}

			if (type === 'auth_required') {
				if (!this.authToken) {
					this.callbacks.onConnectionState('auth_failed', 'Server requires an Auth Token / PIN')
					this.shouldReconnect = false
					ws.close()
					return
				}
				this.callbacks.onConnectionState('authenticating')
				ws.send(JSON.stringify({ type: 'auth', token: this.authToken }))
				return
			}

			if (type === 'auth_result') {
				if (msg.ok === true) {
					this.callbacks.onConnectionState('connected')
				} else {
					const errText = String(msg.error ?? 'Authentication failed')
					this.callbacks.onConnectionState('auth_failed', errText)
					this.callbacks.onLog('error', `Authentication failed: ${errText}`)
				}
				return
			}

			if (type === 'event') {
				const eventName = String(msg.event ?? '')
				const data = (msg.data ?? {}) as Record<string, unknown>
				this.callbacks.onEvent(eventName, data)
				return
			}

			if (type === 'response') {
				const id = String(msg.id ?? '')
				const entry = this.pending.get(id)
				if (entry) {
					clearTimeout(entry.timer)
					this.pending.delete(id)
					if (msg.ok === false) {
						entry.reject(new Error(String(msg.error ?? 'Command failed')))
					} else {
						entry.resolve(msg)
					}
				}
				return
			}
		})

		ws.on('close', (code, reason) => {
			this.clearTimers()
			this.rejectAllPending(new Error(`Socket closed (${code})`))
			if (this.ws === ws) {
				this.ws = null
			}
			if (code === 4001) {
				this.callbacks.onConnectionState('auth_failed', reason.toString('utf8') || 'Invalid Auth Token')
				return
			}
			this.callbacks.onConnectionState('disconnected', `Closed (${code})`)
			this.scheduleReconnect()
		})

		ws.on('error', (err) => {
			this.callbacks.onLog('warn', `WebSocket error: ${err.message}`)
		})
	}

	private scheduleReconnect(): void {
		if (!this.shouldReconnect || this.reconnectTimer) return
		this.reconnectTimer = setTimeout(() => {
			this.reconnectTimer = null
			if (this.shouldReconnect) {
				this.openSocket()
			}
		}, this.reconnectIntervalMs)
	}

	private clearTimers(): void {
		if (this.reconnectTimer) {
			clearTimeout(this.reconnectTimer)
			this.reconnectTimer = null
		}
		if (this.pingTimer) {
			clearInterval(this.pingTimer)
			this.pingTimer = null
		}
	}

	private rejectAllPending(err: Error): void {
		for (const [, req] of this.pending) {
			clearTimeout(req.timer)
			req.reject(err)
		}
		this.pending.clear()
	}
}
