import {
	InstanceBase,
	InstanceStatus,
	type CompanionActionSchema,
	type CompanionFeedbackSchema,
	type CompanionOptionValues,
	type CompanionVariableValues,
	type SomeCompanionConfigField,
} from '@companion-module/base'
import { getActions } from './actions.js'
import { FohMediaClient, type ConnectionState } from './client.js'
import { getConfigFields, type FohMediaConfig, type FohMediaSecrets } from './config.js'
import { getFeedbacks } from './feedbacks.js'
import { getPresetBundle } from './presets.js'
import {
	computeSchemaFingerprint,
	createEmptyState,
	type DisplayState,
	type FullState,
	type MediaState,
	type PresentationState,
	type ShowState,
	type SlideState,
	type TimerEntry,
	type TransitionState,
} from './state.js'
import { getTimerVariableValues, getVariableDefinitions, getVariableValues } from './variables.js'

export { UpgradeScripts } from './upgrades.js'

interface FohMediaTypes {
	config: FohMediaConfig
	secrets: FohMediaSecrets
	actions: Record<string, CompanionActionSchema<CompanionOptionValues>>
	feedbacks: Record<string, CompanionFeedbackSchema<CompanionOptionValues>>
	variables: CompanionVariableValues
}

export default class FohMediaInstance extends InstanceBase<FohMediaTypes> {
	private config: FohMediaConfig = {
		host: '127.0.0.1',
		port: 8091,
		reconnectIntervalMs: 3000,
	}
	private secrets: FohMediaSecrets = { authToken: '' }
	private state: FullState = createEmptyState()
	private client: FohMediaClient
	private timerTickInterval: NodeJS.Timeout | null = null
	private lastSchemaFingerprint = ''

	constructor(internal: unknown) {
		super(internal)
		this.client = new FohMediaClient({
			onConnectionState: (connState, detail) => this.handleConnectionState(connState, detail),
			onEvent: (eventName, data) => this.handleServerEvent(eventName, data),
			onLog: (level, msg) => this.log(level, msg),
		})
	}

	async init(config: FohMediaConfig, _isFirstInit: boolean, secrets: FohMediaSecrets): Promise<void> {
		this.config = {
			host: config.host || '127.0.0.1',
			port: Number(config.port) || 8091,
			reconnectIntervalMs: Number(config.reconnectIntervalMs) || 3000,
		}
		this.secrets = { authToken: String(secrets?.authToken ?? '') }

		this.refreshDefinitionsIfNeeded(true)
		this.updateStatus(InstanceStatus.Connecting)
		this.connectClient()
	}

	async destroy(): Promise<void> {
		this.stopLocalTimerTicker()
		this.client.disconnect()
	}

	async configUpdated(config: FohMediaConfig, secrets: FohMediaSecrets): Promise<void> {
		this.config = {
			host: config.host || '127.0.0.1',
			port: Number(config.port) || 8091,
			reconnectIntervalMs: Number(config.reconnectIntervalMs) || 3000,
		}
		this.secrets = { authToken: String(secrets?.authToken ?? '') }
		// Refresh definitions if the user renamed the Companion connection label
		this.refreshDefinitionsIfNeeded(false)
		this.connectClient()
	}

	getConfigFields(): SomeCompanionConfigField[] {
		return getConfigFields()
	}

	private connectClient(): void {
		this.client.connect(
			this.config.host,
			this.config.port,
			this.secrets.authToken ?? '',
			this.config.reconnectIntervalMs,
		)
	}

	private async sendCommandSafe(cmd: string, params: Record<string, unknown> = {}): Promise<void> {
		try {
			await this.client.sendCommand(cmd, params)
		} catch (err) {
			const msg = err instanceof Error ? err.message : String(err)
			this.log('warn', `Command '${cmd}' failed: ${msg}`)
		}
	}

	private handleConnectionState(connState: ConnectionState, detail?: string): void {
		switch (connState) {
			case 'connected':
				this.updateStatus(InstanceStatus.Ok)
				break
			case 'connecting':
			case 'authenticating':
				this.updateStatus(InstanceStatus.Connecting, detail)
				break
			case 'auth_failed':
				this.updateStatus(InstanceStatus.AuthenticationFailure, detail ?? 'Invalid Auth Token')
				break
			case 'disconnected':
				this.updateStatus(InstanceStatus.Disconnected, detail)
				break
		}
	}

	private handleServerEvent(eventName: string, data: Record<string, unknown>): void {
		let maybeSchemaChanged = false

		if (eventName === 'state.full') {
			if (data.presentation) this.state.presentation = data.presentation as PresentationState
			if (data.slide) this.state.slide = data.slide as SlideState
			if (data.show) this.state.show = data.show as ShowState
			if (Array.isArray(data.displays)) this.state.displays = data.displays as DisplayState[]
			if (data.timers && typeof data.timers === 'object') {
				const tObj = data.timers as Record<string, unknown>
				this.state.timers = {
					serverEpochMs: Number(tObj.serverEpochMs ?? Date.now()),
					receivedAtMs: Date.now(),
					timers: Array.isArray(tObj.timers) ? (tObj.timers as TimerEntry[]) : [],
				}
			}
			if (data.transition) this.state.transition = data.transition as TransitionState
			if (data.media) this.state.media = data.media as MediaState
			maybeSchemaChanged = true
		} else if (eventName === 'state.presentation') {
			this.state.presentation = data as unknown as PresentationState
		} else if (eventName === 'state.slide') {
			this.state.slide = data as unknown as SlideState
		} else if (eventName === 'state.show') {
			this.state.show = data as unknown as ShowState
			maybeSchemaChanged = true
		} else if (eventName === 'state.displays') {
			if (Array.isArray(data.displays)) {
				this.state.displays = data.displays as DisplayState[]
				maybeSchemaChanged = true
			}
		} else if (eventName === 'state.timers') {
			this.state.timers = {
				serverEpochMs: Number(data.serverEpochMs ?? Date.now()),
				receivedAtMs: Date.now(),
				timers: Array.isArray(data.timers) ? (data.timers as TimerEntry[]) : [],
			}
			maybeSchemaChanged = true
		} else if (eventName === 'state.transition') {
			this.state.transition = data as unknown as TransitionState
		} else if (eventName === 'state.media') {
			this.state.media = data as unknown as MediaState
			maybeSchemaChanged = true
		}

		if (maybeSchemaChanged) {
			this.refreshDefinitionsIfNeeded(false)
		}
		this.setVariableValues(getVariableValues(this.state))
		this.checkAllFeedbacks()
		this.syncLocalTimerTicker()
	}

	private refreshDefinitionsIfNeeded(force: boolean): void {
		const nextFingerprint = computeSchemaFingerprint(this.state, this.label || 'fohmedia')
		if (!force && nextFingerprint === this.lastSchemaFingerprint) {
			return
		}
		this.lastSchemaFingerprint = nextFingerprint
		this.refreshAllDefinitions()
	}

	private refreshAllDefinitions(): void {
		const sender = {
			sendCommand: (cmd: string, params?: Record<string, unknown>) => this.sendCommandSafe(cmd, params),
		}
		this.setActionDefinitions(getActions(sender, this.state))
		this.setFeedbackDefinitions(getFeedbacks(this.state))
		this.setVariableDefinitions(getVariableDefinitions(this.state))
		const { sections, presets } = getPresetBundle(this.state, this.label || 'fohmedia')
		this.setPresetDefinitions(sections, presets)
	}

	private syncLocalTimerTicker(): void {
		const needsTick = this.state.timers.timers.some((t) => t.type === 'clock' || t.state === 'running')
		if (needsTick && !this.timerTickInterval) {
			this.timerTickInterval = setInterval(() => {
				this.setVariableValues(getTimerVariableValues(this.state))
				this.checkFeedbacks('timer_state')
			}, 1000)
		} else if (!needsTick && this.timerTickInterval) {
			this.stopLocalTimerTicker()
		}
	}

	private stopLocalTimerTicker(): void {
		if (this.timerTickInterval) {
			clearInterval(this.timerTickInterval)
			this.timerTickInterval = null
		}
	}
}
