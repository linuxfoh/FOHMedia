import { combineRgb, type CompanionFeedbackDefinitions } from '@companion-module/base'
import {
	buildAvailableShowChoices,
	buildDeckChoices,
	buildLoadedShowChoices,
	buildScreenChoices,
	buildSectionChoices,
	buildTimerChoices,
	TRANSITION_CHOICES,
} from './actions.js'
import {
	computeTimerDisplay,
	contrastTextColor,
	parseHexColor,
	type DisplayState,
	type FullState,
} from './state.js'

function findDisplay(state: FullState, screenName: string): DisplayState | undefined {
	const needle = screenName.trim().toLowerCase()
	return state.displays.find((d) => d.name.toLowerCase() === needle)
}

export function getFeedbacks(state: FullState): CompanionFeedbackDefinitions {
	const screenChoicesSingle = buildScreenChoices(state, false)
	const timerChoices = buildTimerChoices(state)
	const deckChoices = buildDeckChoices(state)
	const loadedShowChoices = buildLoadedShowChoices(state)
	const availableShowChoices = buildAvailableShowChoices(state)
	const sectionChoices = buildSectionChoices(state)
	const defaultScreen = String(screenChoicesSingle[0]?.id ?? 'Audience')
	const defaultTimer = String(timerChoices[0]?.id ?? '1')

	return {
		presentation_live: {
			type: 'boolean',
			name: 'Presentation: Is Live',
			description: 'True when FOHMedia is actively presenting to displays.',
			defaultStyle: {
				bgcolor: combineRgb(22, 163, 74),
				color: combineRgb(255, 255, 255),
			},
			options: [],
			callback: () => state.presentation.isRunning,
		},

		presentation_stop_armed: {
			type: 'boolean',
			name: 'Presentation: Stop Armed (Press Again to Confirm)',
			description: 'True during the 3-second confirmation window after the first press of Stop Presentation.',
			defaultStyle: {
				bgcolor: combineRgb(220, 38, 38),
				color: combineRgb(255, 255, 255),
				text: 'PRESS AGAIN\\nTO STOP!',
			},
			options: [],
			callback: () => state.presentation.stopArmed,
		},

		slide_section_color: {
			type: 'advanced',
			name: 'Slide: Match Active Section Color',
			description: "Dynamically colors the button using FOHMedia's active section badge color.",
			options: [],
			callback: () => {
				const bg = parseHexColor(state.slide.sectionColor, 0x2d2d2d)
				return {
					bgcolor: bg,
					color: contrastTextColor(bg),
				}
			},
		},

		slide_boundary: {
			type: 'boolean',
			name: 'Navigation: At Slide / Deck Boundary',
			description: 'True when at the first/last slide or first/last deck (useful for dimming navigation keys).',
			defaultStyle: {
				bgcolor: combineRgb(30, 30, 36),
				color: combineRgb(110, 114, 128),
			},
			options: [
				{
					type: 'dropdown',
					id: 'boundary',
					label: 'Boundary Condition',
					default: 'first_slide',
					choices: [
						{ id: 'first_slide', label: 'At First Slide of Deck' },
						{ id: 'last_slide', label: 'At Last Slide of Deck' },
						{ id: 'first_deck', label: 'At First Deck of Service' },
						{ id: 'last_deck', label: 'At Last Deck of Service' },
						{ id: 'first_show', label: 'At First Loaded Show / Service' },
						{ id: 'last_show', label: 'At Last Loaded Show / Service' },
					],
				},
			],
			callback: (feedback) => {
				const b = String(feedback.options.boundary ?? 'first_slide')
				if (b === 'first_slide') return state.slide.isFirstSlide
				if (b === 'last_slide') return state.slide.isLastSlide
				if (b === 'first_deck') return state.show.isFirstDeck
				if (b === 'last_deck') return state.show.isLastDeck
				if (b === 'first_show') return state.show.isFirstShow
				if (b === 'last_show') return state.show.isLastShow
				return false
			},
		},

		show_active: {
			type: 'boolean',
			name: 'Service / Show: Is Active Show',
			description: 'True when the specified show/service is currently active.',
			defaultStyle: {
				bgcolor: combineRgb(255, 140, 0),
				color: combineRgb(0, 0, 0),
			},
			options: [
				{
					type: 'dropdown',
					id: 'show',
					label: 'Show / Service (Name or Index)',
					default: String(loadedShowChoices[0]?.id ?? ''),
					choices: loadedShowChoices,
					allowCustom: true,
				},
			],
			callback: (feedback) => {
				const raw = String(feedback.options.show ?? '').trim()
				if (!raw) return false
				if (/^\d+$/.test(raw)) {
					return state.show.showIndex === Number.parseInt(raw, 10)
				}
				return state.show.showName.toLowerCase() === raw.toLowerCase()
			},
		},

		show_loaded: {
			type: 'boolean',
			name: 'Service / Show: Is Show Currently Loaded',
			description: 'True when the specified show/service is open in FOHMedia.',
			defaultStyle: {
				bgcolor: combineRgb(22, 163, 74),
				color: combineRgb(255, 255, 255),
			},
			options: [
				{
					type: 'dropdown',
					id: 'name',
					label: 'Show / Service Name',
					default: String(availableShowChoices[0]?.id ?? ''),
					choices: availableShowChoices,
					allowCustom: true,
				},
			],
			callback: (feedback) => {
				const raw = String(feedback.options.name ?? '').trim().toLowerCase()
				if (!raw) return false
				return (state.show.loadedShows ?? []).some((s) => s.name.toLowerCase() === raw)
			},
		},

		deck_active: {
			type: 'boolean',
			name: 'Deck: Is Active Deck',
			description: 'True when the chosen deck is currently selected.',
			defaultStyle: {
				bgcolor: combineRgb(255, 140, 0),
				color: combineRgb(0, 0, 0),
			},
			options: [
				{
					type: 'dropdown',
					id: 'deck',
					label: 'Deck (Index or Name)',
					default: String(deckChoices[0]?.id ?? '1'),
					choices: deckChoices,
					allowCustom: true,
				},
			],
			callback: (feedback) => {
				const raw = String(feedback.options.deck ?? '').trim()
				if (/^\d+$/.test(raw)) {
					return state.show.deckIndex === Number.parseInt(raw, 10)
				}
				return state.show.deckName.toLowerCase() === raw.toLowerCase()
			},
		},

		section_active: {
			type: 'boolean',
			name: 'Section: Is Active Section',
			description: 'True when the active slide belongs to the specified section.',
			defaultStyle: {
				bgcolor: combineRgb(255, 140, 0),
				color: combineRgb(0, 0, 0),
			},
			options: [
				{
					type: 'dropdown',
					id: 'section',
					label: 'Section Name',
					default: String(sectionChoices[0]?.id ?? 'Chorus'),
					choices: sectionChoices,
					allowCustom: true,
				},
			],
			callback: (feedback) => {
				const target = String(feedback.options.section ?? '').trim().toLowerCase()
				return target !== '' && state.slide.sectionName.toLowerCase() === target
			},
		},

		display_clear_foreground: {
			type: 'boolean',
			name: 'Display: Foreground Cleared',
			description: 'True when Clear Foreground is active on the selected display.',
			defaultStyle: {
				bgcolor: combineRgb(220, 38, 38),
				color: combineRgb(255, 255, 255),
			},
			options: [
				{
					type: 'dropdown',
					id: 'screen',
					label: 'Display',
					default: defaultScreen,
					choices: screenChoicesSingle,
					allowCustom: true,
				},
			],
			callback: (feedback) => Boolean(findDisplay(state, String(feedback.options.screen ?? defaultScreen))?.clearForeground),
		},

		display_clear_background: {
			type: 'boolean',
			name: 'Display: Background Cleared',
			description: 'True when Clear Background is active on the selected display.',
			defaultStyle: {
				bgcolor: combineRgb(220, 38, 38),
				color: combineRgb(255, 255, 255),
			},
			options: [
				{
					type: 'dropdown',
					id: 'screen',
					label: 'Display',
					default: defaultScreen,
					choices: screenChoicesSingle,
					allowCustom: true,
				},
			],
			callback: (feedback) => Boolean(findDisplay(state, String(feedback.options.screen ?? defaultScreen))?.clearBackground),
		},

		display_locked: {
			type: 'boolean',
			name: 'Display: Is Locked / Frozen',
			description: 'True when Lock Display is enabled on the selected display.',
			defaultStyle: {
				bgcolor: combineRgb(217, 119, 6),
				color: combineRgb(255, 255, 255),
			},
			options: [
				{
					type: 'dropdown',
					id: 'screen',
					label: 'Display',
					default: defaultScreen,
					choices: screenChoicesSingle,
					allowCustom: true,
				},
			],
			callback: (feedback) => Boolean(findDisplay(state, String(feedback.options.screen ?? defaultScreen))?.locked),
		},

		display_blackout: {
			type: 'boolean',
			name: 'Display: Both Foreground & Background Cleared',
			description: 'True when both Clear Foreground and Clear Background are active on the selected display.',
			defaultStyle: {
				bgcolor: combineRgb(185, 28, 28),
				color: combineRgb(255, 255, 255),
			},
			options: [
				{
					type: 'dropdown',
					id: 'screen',
					label: 'Display',
					default: defaultScreen,
					choices: screenChoicesSingle,
					allowCustom: true,
				},
			],
			callback: (feedback) => {
				const d = findDisplay(state, String(feedback.options.screen ?? defaultScreen))
				return Boolean(d && d.clearForeground && d.clearBackground)
			},
		},

		display_output_state: {
			type: 'boolean',
			name: 'Display: Output State Matches',
			description: 'True when the display matches the selected output mode (Live, Monitor-Only, Disabled).',
			defaultStyle: {
				bgcolor: combineRgb(22, 163, 74),
				color: combineRgb(255, 255, 255),
			},
			options: [
				{
					type: 'dropdown',
					id: 'screen',
					label: 'Display',
					default: defaultScreen,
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
			callback: (feedback) => {
				const d = findDisplay(state, String(feedback.options.screen ?? defaultScreen))
				return d?.outputState === String(feedback.options.state ?? 'live')
			},
		},

		timer_state: {
			type: 'boolean',
			name: 'Timer: State Matches',
			description: 'True when a timer is Stopped, Running, or Expired.',
			defaultStyle: {
				bgcolor: combineRgb(22, 163, 74),
				color: combineRgb(255, 255, 255),
			},
			options: [
				{
					type: 'dropdown',
					id: 'timer',
					label: 'Timer',
					default: defaultTimer,
					choices: timerChoices,
					allowCustom: true,
				},
				{
					type: 'dropdown',
					id: 'state',
					label: 'State',
					default: 'running',
					choices: [
						{ id: 'running', label: 'Running' },
						{ id: 'stopped', label: 'Stopped' },
						{ id: 'expired', label: 'Expired / Overtime' },
					],
				},
			],
			callback: (feedback) => {
				const raw = String(feedback.options.timer ?? '').trim()
				const timer = /^\d+$/.test(raw)
					? state.timers.timers.find((t) => t.index === Number.parseInt(raw, 10))
					: state.timers.timers.find((t) => t.id === raw || t.name.toLowerCase() === raw.toLowerCase())
				if (!timer) return false
				const computed = computeTimerDisplay(timer, state.timers)
				return computed.state === String(feedback.options.state ?? 'running')
			},
		},

		transition_type_active: {
			type: 'boolean',
			name: 'Transition: Active Type Matches',
			description: 'True when the active FOHMedia transition matches the chosen type.',
			defaultStyle: {
				bgcolor: combineRgb(255, 140, 0),
				color: combineRgb(0, 0, 0),
			},
			options: [
				{
					type: 'dropdown',
					id: 'type',
					label: 'Transition Type',
					default: 'Dissolve',
					choices: TRANSITION_CHOICES,
				},
			],
			callback: (feedback) =>
				state.transition.type.toLowerCase() === String(feedback.options.type ?? 'Cut').toLowerCase(),
		},
	}
}
