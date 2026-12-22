import { Regex, type JsonValue, type SomeCompanionConfigField } from '@companion-module/base'

export interface FohMediaConfig {
	[key: string]: JsonValue
	host: string
	port: number
	reconnectIntervalMs: number
}

export interface FohMediaSecrets {
	[key: string]: JsonValue
	authToken: string
}

export function getConfigFields(): SomeCompanionConfigField[] {
	return [
		{
			type: 'static-text',
			id: 'info',
			width: 12,
			label: 'FOHMedia Remote Control Server',
			value:
				'Connect to FOHMedia Settings → Network & Cast → Remote Control / Companion Server. Use 127.0.0.1 when Companion runs on the same computer as FOHMedia.',
		},
		{
			type: 'textinput',
			id: 'host',
			label: 'FOHMedia Host / IP',
			width: 8,
			default: '127.0.0.1',
			regex: Regex.HOSTNAME,
		},
		{
			type: 'number',
			id: 'port',
			label: 'Control Server Port',
			width: 4,
			min: 1024,
			max: 65535,
			default: 8091,
		},
		{
			type: 'secret-text',
			id: 'authToken',
			label: 'Auth Token / PIN (Optional)',
			tooltip: 'Must match the Auth Token / PIN configured in FOHMedia if one is set.',
			width: 8,
			default: '',
		},
		{
			type: 'number',
			id: 'reconnectIntervalMs',
			label: 'Reconnect Interval (ms)',
			width: 4,
			min: 500,
			max: 30000,
			default: 3000,
		},
	]
}
