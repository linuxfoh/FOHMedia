import type { CompanionActionDefinitions, DropdownChoice } from '@companion-module/base'
import type { FullState } from './state.js'

export interface ActionSender {
	sendCommand: (cmd: string, params?: Record<string, unknown>) => Promise<void>
}

export function buildScreenChoices(state: FullState, includeAll = true): DropdownChoice[] {
	const choices: DropdownChoice[] = []
	if (includeAll) {
		choices.push({ id: 'all', label: 'All Displays' })
	}
	if (state.displays.length > 0) {
		for (const d of state.displays) {
			choices.push({ id: d.name, label: d.name })
		}
	} else {
		choices.push({ id: 'Audience', label: 'Audience' })
		choices.push({ id: 'Stage', label: 'Stage' })
	}
	return choices
}

export function buildTimerChoices(state: FullState): DropdownChoice[] {
	if (state.timers.timers.length === 0) {
		return [{ id: '1', label: 'Timer 1 (Index)' }]
	}
	const nameCounts = new Map<string, number>()
	for (const t of state.timers.timers) {
		const key = t.name.trim().toLowerCase()
		nameCounts.set(key, (nameCounts.get(key) ?? 0) + 1)
	}
	return state.timers.timers.map((t) => {
		const trimmed = t.name.trim()
		const isUnique = trimmed !== '' && (nameCounts.get(trimmed.toLowerCase()) ?? 0) === 1
		return {
			id: isUnique ? trimmed : t.id,
			label: `${t.index}. ${t.name} (${t.type})`,
		}
	})
}

export function buildDeckChoices(state: FullState): DropdownChoice[] {
	if (state.show.decks.length === 0) {
		return [{ id: '1', label: 'Deck 1' }]
	}
	return state.show.decks.map((d) => ({
		id: String(d.index),
		label: `${d.index}. ${d.name}`,
	}))
}

export function buildLoadedShowChoices(state: FullState): DropdownChoice[] {
	if (!state.show.loadedShows || state.show.loadedShows.length === 0) {
		return [{ id: '', label: '(No Shows Loaded)' }]
	}
	return state.show.loadedShows.map((s) => ({
		id: s.name,
		label: `${s.index}. ${s.name} (${s.deckCount} decks)`,
	}))
}

export function buildAvailableShowChoices(state: FullState): DropdownChoice[] {
	if (!state.show.availableShows || state.show.availableShows.length === 0) {
		return [{ id: '', label: '(Type Show / Service Name)' }]
	}
	return state.show.availableShows.map((s) => ({
		id: s.title,
		label: s.title,
	}))
}

export function buildSectionChoices(state: FullState): DropdownChoice[] {
	if (state.show.sections.length === 0) {
		return [
			{ id: 'Verse 1', label: 'Verse 1' },
			{ id: 'Chorus', label: 'Chorus' },
			{ id: 'Bridge', label: 'Bridge' },
			{ id: 'Blank', label: 'Blank' },
		]
	}
	return state.show.sections.map((s) => ({
		id: s.name,
		label: `${s.name} (Slide ${s.firstSlideIndex})`,
	}))
}

export function buildArrangementChoices(state: FullState): DropdownChoice[] {
	if (state.show.arrangements.length === 0) {
		return [{ id: 'Default', label: 'Default' }]
	}
	return state.show.arrangements.map((a) => ({ id: a, label: a }))
}

export function buildMediaChoices(state: FullState): DropdownChoice[] {
	const choices: DropdownChoice[] = [{ id: '', label: '(Clear / None)' }]
	for (const v of state.media.videos) {
		choices.push({ id: v, label: `[Video] ${v}` })
	}
	for (const img of state.media.images) {
		choices.push({ id: img, label: `[Image] ${img}` })
	}
	return choices
}

export const TRANSITION_CHOICES: DropdownChoice[] = [
	{ id: 'Cut', label: 'Cut' },
	{ id: 'Dissolve', label: 'Dissolve' },
	{ id: 'Fade', label: 'Fade' },
	{ id: 'Slide Left', label: 'Slide Left' },
	{ id: 'Slide Right', label: 'Slide Right' },
	{ id: 'Slide Up', label: 'Slide Up' },
	{ id: 'Slide Down', label: 'Slide Down' },
]

function timerTargetParams(timerIdOrIndex: string): Record<string, unknown> {
	const raw = String(timerIdOrIndex ?? '').trim()
	if (/^\d+$/.test(raw)) {
		return { index: Number.parseInt(raw, 10) }
	}
	return { id: raw, name: raw }
}

export function getActions(sender: ActionSender, state: FullState): CompanionActionDefinitions {
	const screenChoicesAll = buildScreenChoices(state, true)
	const screenChoicesSingle = buildScreenChoices(state, false)
	const timerChoices = buildTimerChoices(state)
	const deckChoices = buildDeckChoices(state)
	const loadedShowChoices = buildLoadedShowChoices(state)
	const availableShowChoices = buildAvailableShowChoices(state)
	const sectionChoices = buildSectionChoices(state)
	const arrangementChoices = buildArrangementChoices(state)
	const mediaChoices = buildMediaChoices(state)

	const defaultScreen = screenChoicesSingle[0]?.id ?? 'Audience'
	const defaultTimer = timerChoices[0]?.id ?? '1'

	return {
		// ── Tier 1: Slide Navigation ──────────────────────────────────────────
		slide_next: {
			name: 'Slide: Next Slide',
			description: 'Advance to the next slide (optionally stepping into the next deck in the same show).',
			options: [
				{
					type: 'checkbox',
					id: 'crossDeck',
					label: 'Step Into Next Deck at End of Deck',
					default: true,
				},
			],
			callback: async (action) => {
				await sender.sendCommand('slide.next', { crossDeck: Boolean(action.options.crossDeck) })
			},
		},

		slide_previous: {
			name: 'Slide: Previous Slide',
			description: 'Go back to the previous slide (optionally stepping into the previous deck in the same show).',
			options: [
				{
					type: 'checkbox',
					id: 'crossDeck',
					label: 'Step Into Previous Deck at Start of Deck',
					default: true,
				},
			],
			callback: async (action) => {
				await sender.sendCommand('slide.previous', { crossDeck: Boolean(action.options.crossDeck) })
			},
		},

		slide_jump: {
			name: 'Slide: Jump to Slide Number',
			description: 'Jump directly to a 1-based slide index, first slide, or last slide.',
			options: [
				{
					type: 'dropdown',
					id: 'mode',
					label: 'Target',
					default: 'index',
					choices: [
						{ id: 'index', label: 'Specific Slide #' },
						{ id: 'first', label: 'First Slide' },
						{ id: 'last', label: 'Last Slide' },
					],
					disableAutoExpression: true,
				},
				{
					type: 'number',
					id: 'index',
					label: 'Slide Number (1-based)',
					default: 1,
					min: 1,
					max: 999,
					isVisibleExpression: "$(options:mode) == 'index'",
				},
			],
			callback: async (action) => {
				const mode = String(action.options.mode ?? 'index')
				if (mode === 'first' || mode === 'last') {
					await sender.sendCommand('slide.jump', { target: mode })
				} else {
					await sender.sendCommand('slide.jump', { index: Number(action.options.index ?? 1) })
				}
			},
		},

		slide_jump_section: {
			name: 'Slide: Jump to Section / Component',
			description: 'Jump to the first slide of a named section (e.g. Verse 1, Chorus, Bridge).',
			options: [
				{
					type: 'dropdown',
					id: 'section',
					label: 'Section',
					default: String(sectionChoices[0]?.id ?? 'Chorus'),
					choices: sectionChoices,
					allowCustom: true,
				},
			],
			callback: async (action) => {
				await sender.sendCommand('slide.jumpSection', { section: String(action.options.section ?? '') })
			},
		},

		slide_jump_blank: {
			name: 'Slide: Jump to Blank Slide',
			description: 'Jump to the [Blank] section if present in the active deck, with optional Clear Foreground fallback.',
			options: [
				{
					type: 'dropdown',
					id: 'fallbackClearScreen',
					label: 'Fallback if No [Blank] Section',
					default: 'Audience',
					choices: [{ id: '', label: 'None (do nothing)' }, ...screenChoicesAll],
					allowCustom: true,
				},
			],
			callback: async (action) => {
				await sender.sendCommand('slide.jumpBlank', {
					fallbackClearScreen: String(action.options.fallbackClearScreen ?? ''),
				})
			},
		},

		// ── Tier 1: Deck & Service Control ────────────────────────────────────
		deck_next: {
			name: 'Deck: Next Deck',
			description: 'Select the next slide deck in the active service.',
			options: [
				{
					type: 'checkbox',
					id: 'jumpToFirst',
					label: 'Jump to First Slide',
					default: true,
				},
			],
			callback: async (action) => {
				await sender.sendCommand('deck.next', { jumpToFirst: Boolean(action.options.jumpToFirst) })
			},
		},

		deck_previous: {
			name: 'Deck: Previous Deck',
			description: 'Select the previous slide deck in the active service.',
			options: [
				{
					type: 'checkbox',
					id: 'jumpToFirst',
					label: 'Jump to First Slide',
					default: true,
				},
			],
			callback: async (action) => {
				await sender.sendCommand('deck.previous', { jumpToFirst: Boolean(action.options.jumpToFirst) })
			},
		},

		deck_select: {
			name: 'Deck: Select Deck',
			description: 'Select a specific deck by index or name.',
			options: [
				{
					type: 'dropdown',
					id: 'deck',
					label: 'Deck (Index or Name)',
					default: String(deckChoices[0]?.id ?? '1'),
					choices: deckChoices,
					allowCustom: true,
				},
				{
					type: 'number',
					id: 'slideIndex',
					label: 'Start at Slide # (1-based)',
					default: 1,
					min: 1,
					max: 999,
				},
			],
			callback: async (action) => {
				const raw = String(action.options.deck ?? '1').trim()
				const slideIndex = Number(action.options.slideIndex ?? 1)
				if (/^\d+$/.test(raw)) {
					await sender.sendCommand('deck.select', { index: Number.parseInt(raw, 10), slideIndex })
				} else {
					await sender.sendCommand('deck.select', { name: raw, slideIndex })
				}
			},
		},

		deck_set_arrangement: {
			name: 'Deck: Switch Arrangement',
			description: 'Switch the active arrangement of the current deck.',
			options: [
				{
					type: 'dropdown',
					id: 'name',
					label: 'Arrangement',
					default: String(arrangementChoices[0]?.id ?? 'Default'),
					choices: arrangementChoices,
					allowCustom: true,
				},
			],
			callback: async (action) => {
				await sender.sendCommand('deck.setArrangement', { name: String(action.options.name ?? '') })
			},
		},

		// ── Tier 1: Multi-Show / Service Navigation & Load/Unload ─────────────
		show_next: {
			name: 'Service / Show: Next Show',
			description: 'Jump straight to the first slide deck of the next loaded show/service.',
			options: [
				{
					type: 'checkbox',
					id: 'jumpToFirstSlide',
					label: 'Jump to First Slide',
					default: true,
				},
			],
			callback: async (action) => {
				await sender.sendCommand('show.next', {
					jumpToFirstSlide: Boolean(action.options.jumpToFirstSlide),
				})
			},
		},

		show_previous: {
			name: 'Service / Show: Previous Show',
			description: 'Jump to the last (or first) slide deck of the previous loaded show/service.',
			options: [
				{
					type: 'dropdown',
					id: 'targetDeck',
					label: 'Target Deck in Previous Show',
					default: 'last',
					choices: [
						{ id: 'last', label: 'Last Slide Deck (Default)' },
						{ id: 'first', label: 'First Slide Deck' },
					],
				},
				{
					type: 'checkbox',
					id: 'jumpToFirstSlide',
					label: 'Jump to First Slide of Deck',
					default: true,
				},
			],
			callback: async (action) => {
				await sender.sendCommand('show.previous', {
					targetDeck: String(action.options.targetDeck ?? 'last'),
					jumpToFirstSlide: Boolean(action.options.jumpToFirstSlide),
				})
			},
		},

		show_select: {
			name: 'Service / Show: Select Loaded Show',
			description: 'Jump directly to a currently loaded show/service by name (spaces supported) or 1-based index.',
			options: [
				{
					type: 'dropdown',
					id: 'show',
					label: 'Loaded Show / Service (Name or Index)',
					default: String(loadedShowChoices[0]?.id ?? ''),
					choices: loadedShowChoices,
					allowCustom: true,
				},
				{
					type: 'dropdown',
					id: 'targetDeck',
					label: 'Target Deck',
					default: 'first',
					choices: [
						{ id: 'first', label: 'First Slide Deck' },
						{ id: 'last', label: 'Last Slide Deck' },
					],
				},
			],
			callback: async (action) => {
				const raw = String(action.options.show ?? '').trim()
				const targetDeck = String(action.options.targetDeck ?? 'first')
				if (/^\d+$/.test(raw)) {
					await sender.sendCommand('show.select', { index: Number.parseInt(raw, 10), targetDeck })
				} else {
					await sender.sendCommand('show.select', { name: raw, targetDeck })
				}
			},
		},

		show_load: {
			name: 'Service / Show: Load / Open Show by Name',
			description:
				'Open a saved show/service from FOHMedia library by name (spaces supported). If already loaded, activates it without duplicating.',
			options: [
				{
					type: 'dropdown',
					id: 'name',
					label: 'Show / Service Name (spaces supported)',
					default: String(availableShowChoices[0]?.id ?? ''),
					choices: availableShowChoices,
					allowCustom: true,
				},
				{
					type: 'checkbox',
					id: 'activate',
					label: 'Jump to First Deck After Loading',
					default: true,
				},
			],
			callback: async (action) => {
				await sender.sendCommand('show.load', {
					name: String(action.options.name ?? '').trim(),
					activate: Boolean(action.options.activate),
				})
			},
		},

		show_unload: {
			name: 'Service / Show: Unload / Close Show',
			description: 'Unload the currently active show/service, or close a specific loaded show by name (spaces supported).',
			options: [
				{
					type: 'dropdown',
					id: 'mode',
					label: 'Target',
					default: 'current',
					choices: [
						{ id: 'current', label: 'Current Active Show / Service' },
						{ id: 'specific', label: 'Specific Show / Service by Name' },
					],
					disableAutoExpression: true,
				},
				{
					type: 'dropdown',
					id: 'name',
					label: 'Show / Service Name (spaces supported)',
					default: String(loadedShowChoices[0]?.id ?? ''),
					choices: loadedShowChoices,
					allowCustom: true,
					isVisibleExpression: "$(options:mode) == 'specific'",
				},
			],
			callback: async (action) => {
				const mode = String(action.options.mode ?? 'current')
				if (mode === 'specific') {
					await sender.sendCommand('show.unload', { name: String(action.options.name ?? '').trim() })
				} else {
					await sender.sendCommand('show.unload', {})
				}
			},
		},

		// ── Tier 1: Presentation Live Control (Press-Twice Stop Safety) ───────
		presentation_start: {
			name: 'Presentation: Start Live Output',
			description: 'Start presenting to all active displays.',
			options: [],
			callback: async () => {
				await sender.sendCommand('presentation.start')
			},
		},

		presentation_stop: {
			name: 'Presentation: Stop Live Output (Press Twice)',
			description:
				'Press once to arm a 3-second confirmation window; press again within 3 seconds to stop presenting.',
			options: [
				{
					type: 'checkbox',
					id: 'bypassPressTwice',
					label: 'Bypass Press-Twice Safety (Immediate Stop)',
					default: false,
				},
			],
			callback: async (action) => {
				await sender.sendCommand('presentation.stop', {
					confirm: Boolean(action.options.bypassPressTwice),
				})
			},
		},

		presentation_toggle: {
			name: 'Presentation: Toggle Live (Press Twice to Stop)',
			description: 'Starts live output immediately when stopped; requires pressing twice within 3s when live.',
			options: [
				{
					type: 'checkbox',
					id: 'bypassPressTwice',
					label: 'Bypass Press-Twice Safety When Stopping',
					default: false,
				},
			],
			callback: async (action) => {
				await sender.sendCommand('presentation.toggle', {
					confirm: Boolean(action.options.bypassPressTwice),
				})
			},
		},

		// ── Tier 2: Timers ────────────────────────────────────────────────────
		timer_control: {
			name: 'Timer: Start / Stop / Toggle / Reset',
			description: 'Control an individual FOHMedia timer.',
			options: [
				{
					type: 'dropdown',
					id: 'timer',
					label: 'Timer',
					default: String(defaultTimer),
					choices: timerChoices,
					allowCustom: true,
				},
				{
					type: 'dropdown',
					id: 'action',
					label: 'Action',
					default: 'toggle',
					choices: [
						{ id: 'toggle', label: 'Toggle Start / Pause' },
						{ id: 'start', label: 'Start' },
						{ id: 'stop', label: 'Pause / Stop' },
						{ id: 'reset', label: 'Reset' },
					],
				},
			],
			callback: async (action) => {
				const op = String(action.options.action ?? 'toggle')
				await sender.sendCommand(`timer.${op}`, timerTargetParams(String(action.options.timer ?? '1')))
			},
		},

		timer_all: {
			name: 'Timer: Start / Stop / Reset All Timers',
			description: 'Control all non-Clock timers simultaneously.',
			options: [
				{
					type: 'dropdown',
					id: 'action',
					label: 'Action',
					default: 'stopAll',
					choices: [
						{ id: 'startAll', label: 'Start All' },
						{ id: 'stopAll', label: 'Stop All' },
						{ id: 'resetAll', label: 'Reset All' },
					],
				},
			],
			callback: async (action) => {
				await sender.sendCommand(`timer.${String(action.options.action ?? 'stopAll')}`)
			},
		},

		timer_adjust: {
			name: 'Timer: Adjust Countdown Duration (+/-)',
			description: 'Add or subtract seconds on a Countdown timer (even while running).',
			options: [
				{
					type: 'dropdown',
					id: 'timer',
					label: 'Timer',
					default: String(defaultTimer),
					choices: timerChoices,
					allowCustom: true,
				},
				{
					type: 'number',
					id: 'deltaSeconds',
					label: 'Delta (seconds, e.g. 60 or -60)',
					default: 60,
					min: -3600,
					max: 3600,
				},
			],
			callback: async (action) => {
				await sender.sendCommand('timer.adjust', {
					...timerTargetParams(String(action.options.timer ?? '1')),
					deltaSeconds: Number(action.options.deltaSeconds ?? 60),
				})
			},
		},

		timer_set_duration: {
			name: 'Timer: Set Countdown Duration',
			description: 'Set a Countdown timer to a specific duration in seconds.',
			options: [
				{
					type: 'dropdown',
					id: 'timer',
					label: 'Timer',
					default: String(defaultTimer),
					choices: timerChoices,
					allowCustom: true,
				},
				{
					type: 'number',
					id: 'durationSeconds',
					label: 'Duration (seconds)',
					default: 300,
					min: 0,
					max: 86400,
				},
			],
			callback: async (action) => {
				await sender.sendCommand('timer.setDuration', {
					...timerTargetParams(String(action.options.timer ?? '1')),
					durationSeconds: Number(action.options.durationSeconds ?? 300),
				})
			},
		},

		timer_set_target_time: {
			name: 'Timer: Set Target Time (hh:mm:ss AM/PM)',
			description: 'Set a Target Time countdown to a specific clock time (e.g. 05:00:00 PM, 5:30 PM, or 17:00:00).',
			options: [
				{
					type: 'dropdown',
					id: 'timer',
					label: 'Timer',
					default: String(defaultTimer),
					choices: timerChoices,
					allowCustom: true,
				},
				{
					type: 'textinput',
					id: 'time',
					label: 'Target Time (hh:mm:ss AM/PM or HH:mm:ss)',
					tooltip: 'Examples: 05:00:00 PM, 5:00 PM, 09:30:00 AM, or 24-hour 17:00:00',
					default: '05:00:00 PM',
				},
				{
					type: 'checkbox',
					id: 'autoStart',
					label: 'Start Timer Immediately',
					default: true,
				},
			],
			callback: async (action) => {
				await sender.sendCommand('timer.setTargetTime', {
					...timerTargetParams(String(action.options.timer ?? '1')),
					time: String(action.options.time ?? '05:00:00 PM').trim(),
					autoStart: Boolean(action.options.autoStart),
				})
			},
		},

		timer_target_preset: {
			name: 'Timer: Set Target Time Preset',
			description: 'Configure a Target Time timer using FOHMedia presets (Next :00, Next :30, +5m, +10m, +15m).',
			options: [
				{
					type: 'dropdown',
					id: 'timer',
					label: 'Timer',
					default: String(defaultTimer),
					choices: timerChoices,
					allowCustom: true,
				},
				{
					type: 'dropdown',
					id: 'preset',
					label: 'Target Preset',
					default: 'next_hour',
					choices: [
						{ id: 'next_hour', label: 'Next :00' },
						{ id: 'next_half', label: 'Next :30' },
						{ id: '+5m', label: '+5 Minutes' },
						{ id: '+10m', label: '+10 Minutes' },
						{ id: '+15m', label: '+15 Minutes' },
					],
				},
				{
					type: 'checkbox',
					id: 'autoStart',
					label: 'Start Timer Immediately',
					default: true,
				},
			],
			callback: async (action) => {
				await sender.sendCommand('timer.setTargetPreset', {
					...timerTargetParams(String(action.options.timer ?? '1')),
					preset: String(action.options.preset ?? 'next_hour'),
					autoStart: Boolean(action.options.autoStart),
				})
			},
		},

		// ── Tier 2: Transitions ───────────────────────────────────────────────
		transition_set_type: {
			name: 'Transition: Set Transition Type',
			description: 'Change the active slide transition type.',
			options: [
				{
					type: 'dropdown',
					id: 'type',
					label: 'Transition Type',
					default: 'Dissolve',
					choices: TRANSITION_CHOICES,
				},
			],
			callback: async (action) => {
				await sender.sendCommand('transition.setType', { type: String(action.options.type ?? 'Cut') })
			},
		},

		transition_set_duration: {
			name: 'Transition: Set Duration (ms)',
			description: 'Change the slide transition duration in milliseconds.',
			options: [
				{
					type: 'number',
					id: 'durationMs',
					label: 'Duration (ms)',
					default: 500,
					min: 0,
					max: 3000,
				},
			],
			callback: async (action) => {
				await sender.sendCommand('transition.setDuration', {
					durationMs: Number(action.options.durationMs ?? 500),
				})
			},
		},

		// ── Tier 3: Per-Display Clear Foreground / Clear Background / Lock ────
		display_clear_foreground: {
			name: 'Display: Clear Foreground (Text & Slide Image)',
			description:
				'Clear or restore foreground content on a display while leaving background media and clocks/timers intact. Blocked while display is locked.',
			options: [
				{
					type: 'dropdown',
					id: 'screen',
					label: 'Display',
					default: String(defaultScreen),
					choices: screenChoicesAll,
					allowCustom: true,
				},
				{
					type: 'dropdown',
					id: 'mode',
					label: 'Mode',
					default: 'toggle',
					choices: [
						{ id: 'toggle', label: 'Toggle' },
						{ id: 'clear', label: 'Clear Foreground' },
						{ id: 'restore', label: 'Restore Foreground' },
					],
				},
			],
			callback: async (action) => {
				const screen = String(action.options.screen ?? defaultScreen)
				const mode = String(action.options.mode ?? 'toggle')
				if (mode === 'toggle') {
					await sender.sendCommand('display.toggleClearForeground', { screen })
				} else {
					await sender.sendCommand('display.setClearForeground', { screen, cleared: mode === 'clear' })
				}
			},
		},

		display_clear_background: {
			name: 'Display: Clear Background (Image & Video)',
			description:
				'Clear or restore background media/color on a display (black or transparent) while leaving foreground and clocks/timers intact. Blocked while locked.',
			options: [
				{
					type: 'dropdown',
					id: 'screen',
					label: 'Display',
					default: String(defaultScreen),
					choices: screenChoicesAll,
					allowCustom: true,
				},
				{
					type: 'dropdown',
					id: 'mode',
					label: 'Mode',
					default: 'toggle',
					choices: [
						{ id: 'toggle', label: 'Toggle' },
						{ id: 'clear', label: 'Clear Background' },
						{ id: 'restore', label: 'Restore Background' },
					],
				},
			],
			callback: async (action) => {
				const screen = String(action.options.screen ?? defaultScreen)
				const mode = String(action.options.mode ?? 'toggle')
				if (mode === 'toggle') {
					await sender.sendCommand('display.toggleClearBackground', { screen })
				} else {
					await sender.sendCommand('display.setClearBackground', { screen, cleared: mode === 'clear' })
				}
			},
		},

		display_lock: {
			name: 'Display: Lock / Freeze Display State',
			description:
				'Freeze a display in its exact current state (clocks/timers keep ticking) until unlocked.',
			options: [
				{
					type: 'dropdown',
					id: 'screen',
					label: 'Display',
					default: String(defaultScreen),
					choices: screenChoicesAll,
					allowCustom: true,
				},
				{
					type: 'dropdown',
					id: 'mode',
					label: 'Mode',
					default: 'toggle',
					choices: [
						{ id: 'toggle', label: 'Toggle Lock' },
						{ id: 'lock', label: 'Lock Display' },
						{ id: 'unlock', label: 'Unlock Display' },
					],
				},
			],
			callback: async (action) => {
				const screen = String(action.options.screen ?? defaultScreen)
				const mode = String(action.options.mode ?? 'toggle')
				if (mode === 'toggle') {
					await sender.sendCommand('display.toggleLocked', { screen })
				} else {
					await sender.sendCommand('display.setLocked', { screen, locked: mode === 'lock' })
				}
			},
		},

		display_blackout_restore: {
			name: 'Display: Blackout / Restore (Foreground + Background)',
			description: 'Clear or restore both Foreground and Background together (keeps timers visible; skips locked displays).',
			options: [
				{
					type: 'dropdown',
					id: 'screen',
					label: 'Display',
					default: 'all',
					choices: screenChoicesAll,
					allowCustom: true,
				},
				{
					type: 'dropdown',
					id: 'mode',
					label: 'Mode',
					default: 'blackout',
					choices: [
						{ id: 'blackout', label: 'Blackout (Clear FG + BG)' },
						{ id: 'restore', label: 'Restore (Show FG + BG)' },
					],
				},
			],
			callback: async (action) => {
				const screen = String(action.options.screen ?? 'all')
				const mode = String(action.options.mode ?? 'blackout')
				await sender.sendCommand(mode === 'restore' ? 'display.restore' : 'display.blackout', { screen })
			},
		},

		display_output_state: {
			name: 'Display: Set Output State (Live / Monitor-Only / Disabled)',
			description: 'Switch a logical display between Live, Monitor-Only, and Disabled.',
			options: [
				{
					type: 'dropdown',
					id: 'screen',
					label: 'Display',
					default: String(defaultScreen),
					choices: screenChoicesSingle,
					allowCustom: true,
				},
				{
					type: 'dropdown',
					id: 'state',
					label: 'Output State',
					default: 'live',
					choices: [
						{ id: 'live', label: 'Live' },
						{ id: 'monitor_only', label: 'Monitor-Only' },
						{ id: 'disabled', label: 'Disabled' },
					],
				},
			],
			callback: async (action) => {
				await sender.sendCommand('display.setOutputState', {
					screen: String(action.options.screen ?? defaultScreen),
					state: String(action.options.state ?? 'live'),
				})
			},
		},

		display_identify: {
			name: 'Display: Identify Screen (Web & Chromecast)',
			description: 'Flash the Identify overlay on connected Web and Chromecast displays for a screen.',
			options: [
				{
					type: 'dropdown',
					id: 'screen',
					label: 'Display',
					default: String(defaultScreen),
					choices: screenChoicesSingle,
					allowCustom: true,
				},
			],
			callback: async (action) => {
				await sender.sendCommand('display.identify', {
					screen: String(action.options.screen ?? defaultScreen),
				})
			},
		},

		// ── Tier 3: Global Background Media ───────────────────────────────────
		background_set: {
			name: 'Background: Set Active Deck Background Media',
			description: 'Assign a motion video or still image background to the active deck, or clear it.',
			options: [
				{
					type: 'dropdown',
					id: 'media',
					label: 'Media File',
					default: '',
					choices: mediaChoices,
					allowCustom: true,
				},
			],
			callback: async (action) => {
				const media = String(action.options.media ?? '').trim()
				if (!media) {
					await sender.sendCommand('background.clear')
				} else {
					await sender.sendCommand('background.set', { media })
				}
			},
		},
	}
}
