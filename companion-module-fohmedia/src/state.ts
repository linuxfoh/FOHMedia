export interface PresentationState {
	isRunning: boolean
	stopArmed: boolean
	stopArmedExpiresAt: number
}

export interface SlideState {
	slideIndex: number
	slideCount: number
	slideText: string
	slideFirstLine: string
	nextSlideText: string
	nextSlideFirstLine: string
	sectionName: string
	nextSectionName: string
	sectionColor: string
	groupSlideIndex: number
	groupSlideCount: number
	hasForegroundImage: boolean
	isFirstSlide: boolean
	isLastSlide: boolean
}

export interface DeckSummary {
	index: number
	name: string
	showName: string
	isActive: boolean
}

export interface SectionSummary {
	name: string
	firstSlideIndex: number
	color: string
}

export interface LoadedShowSummary {
	index: number
	name: string
	deckCount: number
	isActive: boolean
}

export interface AvailableShowSummary {
	title: string
	path: string
}

export interface ShowState {
	showName: string
	showIndex: number
	showCount: number
	isFirstShow: boolean
	isLastShow: boolean
	loadedShows: LoadedShowSummary[]
	availableShows: AvailableShowSummary[]
	deckName: string
	deckIndex: number
	deckCount: number
	showProgress: string
	isFirstDeck: boolean
	isLastDeck: boolean
	activeArrangement: string
	globalBackgroundMedia: string
	decks: DeckSummary[]
	sections: SectionSummary[]
	arrangements: string[]
}

export interface DisplayState {
	id: string
	name: string
	outputState: 'live' | 'monitor_only' | 'disabled'
	clearForeground: boolean
	clearBackground: boolean
	locked: boolean
	webClients: number
	castTargetCount: number
}

export interface TimerEntry {
	id: string
	index: number
	name: string
	type: 'stopwatch' | 'countdownDuration' | 'countdownToTime' | 'clock'
	state: 'stopped' | 'running' | 'expired'
	durationMs?: number
	accumulatedMs?: number
	lastStartTimeEpoch?: number
	endEpochMs?: number
	visibleWhenStopped?: boolean
	timezone?: string
	utcOffsetSec?: number
	formatString?: string
	is24Hour?: boolean
	currentString?: string
	isNegative?: boolean
}

export interface TimersState {
	serverEpochMs: number
	receivedAtMs: number
	timers: TimerEntry[]
}

export interface TransitionState {
	type: string
	durationMs: number
}

export interface MediaState {
	images: string[]
	videos: string[]
}

export interface FullState {
	presentation: PresentationState
	slide: SlideState
	show: ShowState
	displays: DisplayState[]
	timers: TimersState
	transition: TransitionState
	media: MediaState
}

export function createEmptyState(): FullState {
	return {
		presentation: {
			isRunning: false,
			stopArmed: false,
			stopArmedExpiresAt: 0,
		},
		slide: {
			slideIndex: 0,
			slideCount: 0,
			slideText: '',
			slideFirstLine: '',
			nextSlideText: '',
			nextSlideFirstLine: '',
			sectionName: '',
			nextSectionName: '',
			sectionColor: '#2d2d2d',
			groupSlideIndex: 0,
			groupSlideCount: 0,
			hasForegroundImage: false,
			isFirstSlide: true,
			isLastSlide: true,
		},
		show: {
			showName: '',
			showIndex: 0,
			showCount: 0,
			isFirstShow: true,
			isLastShow: true,
			loadedShows: [],
			availableShows: [],
			deckName: '',
			deckIndex: 0,
			deckCount: 0,
			showProgress: '',
			isFirstDeck: true,
			isLastDeck: true,
			activeArrangement: '',
			globalBackgroundMedia: '',
			decks: [],
			sections: [],
			arrangements: [],
		},
		displays: [],
		timers: {
			serverEpochMs: Date.now(),
			receivedAtMs: Date.now(),
			timers: [],
		},
		transition: {
			type: 'Cut',
			durationMs: 0,
		},
		media: {
			images: [],
			videos: [],
		},
	}
}

export function slugify(input: string): string {
	return input
		.trim()
		.toLowerCase()
		.replace(/[^a-z0-9]+/g, '_')
		.replace(/^_+|_+$/g, '')
}

export function parseHexColor(hex: string, fallback = 0x2d2d2d): number {
	if (!hex) return fallback
	const clean = hex.trim().replace(/^#/, '')
	if (clean.length === 6) {
		const n = Number.parseInt(clean, 16)
		return Number.isNaN(n) ? fallback : n
	}
	if (clean.length === 8) {
		// #AARRGGBB -> RRGGBB
		const n = Number.parseInt(clean.slice(2), 16)
		return Number.isNaN(n) ? fallback : n
	}
	return fallback
}

export function contrastTextColor(rgb: number): number {
	const r = (rgb >> 16) & 0xff
	const g = (rgb >> 8) & 0xff
	const b = rgb & 0xff
	const luminance = (0.299 * r + 0.587 * g + 0.114 * b) / 255
	return luminance > 0.58 ? 0x000000 : 0xffffff
}

function pad2(n: number): string {
	return String(Math.max(0, Math.floor(n))).padStart(2, '0')
}

function formatDurationMs(ms: number): string {
	const totalSecs = Math.max(0, Math.floor(ms / 1000))
	const h = Math.floor(totalSecs / 3600)
	const m = Math.floor((totalSecs % 3600) / 60)
	const s = totalSecs % 60
	if (h > 0) return `${pad2(h)}:${pad2(m)}:${pad2(s)}`
	return `${pad2(m)}:${pad2(s)}`
}

export function computeTimerDisplay(
	timer: TimerEntry,
	timersState: TimersState,
	nowMs = Date.now(),
): { text: string; state: 'stopped' | 'running' | 'expired'; isNegative: boolean } {
	const clockDelta = timersState.serverEpochMs - timersState.receivedAtMs
	const hostNow = nowMs + clockDelta

	if (timer.type === 'clock') {
		try {
			const date = new Date(hostNow)
			const opts: Intl.DateTimeFormatOptions = {
				hour: '2-digit',
				minute: '2-digit',
				second: '2-digit',
				hour12: !timer.is24Hour,
			}
			if (timer.timezone && timer.timezone !== 'Local') {
				opts.timeZone = timer.timezone
			}
			return { text: new Intl.DateTimeFormat('en-US', opts).format(date), state: 'running', isNegative: false }
		} catch {
			return { text: timer.currentString || '', state: 'running', isNegative: false }
		}
	}

	if (timer.state === 'stopped') {
		if (timer.currentString) {
			return { text: timer.currentString, state: 'stopped', isNegative: Boolean(timer.isNegative) }
		}
		if (timer.type === 'countdownDuration') {
			return { text: formatDurationMs(timer.durationMs ?? 0), state: 'stopped', isNegative: false }
		}
		return { text: '00:00', state: 'stopped', isNegative: false }
	}

	if (timer.state === 'expired') {
		return { text: '00:00', state: 'expired', isNegative: true }
	}

	// Running
	if (timer.type === 'stopwatch') {
		const elapsed = (timer.accumulatedMs ?? 0) + Math.max(0, hostNow - (timer.lastStartTimeEpoch ?? hostNow))
		return { text: formatDurationMs(elapsed), state: 'running', isNegative: false }
	}

	if (timer.type === 'countdownDuration' || timer.type === 'countdownToTime') {
		const endMs = timer.endEpochMs ?? hostNow
		const remaining = endMs - hostNow
		if (remaining <= 0) {
			return { text: '00:00', state: 'expired', isNegative: true }
		}
		return { text: formatDurationMs(remaining), state: 'running', isNegative: false }
	}

	return { text: timer.currentString || '', state: timer.state, isNegative: Boolean(timer.isNegative) }
}
