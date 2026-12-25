import {
	combineRgb,
	type CompanionPresetDefinitions,
	type CompanionPresetSection,
	type CompanionSimplePresetDefinition,
} from '@companion-module/base'
import { TRANSITION_CHOICES } from './actions.js'
import { contrastTextColor, parseHexColor, slugify, uniqueSlugs, type FullState } from './state.js'

export interface PresetBundle {
	sections: CompanionPresetSection[]
	presets: CompanionPresetDefinitions
}

const DARK_BG = combineRgb(24, 24, 30)
const SLATE_BG = combineRgb(36, 38, 48)
const WHITE = combineRgb(255, 255, 255)
const GREEN = combineRgb(22, 163, 74)
const RED = combineRgb(220, 38, 38)
const AMBER = combineRgb(217, 119, 6)
const ORANGE = combineRgb(255, 140, 0)

export function getPresetBundle(state: FullState, connectionLabel: string): PresetBundle {
	const presets: CompanionPresetDefinitions = {}
	const sections: CompanionPresetSection[] = []

	const v = (name: string) => `$(${connectionLabel}:${name})`

	const add = (id: string, def: CompanionSimplePresetDefinition): string => {
		presets[id] = def
		return id
	}

	// ── 1. Compact 6-Key Stream Deck Mini Starter Pack ────────────────────────
	const miniIds: string[] = [
		add('mini_prev_slide', {
			type: 'simple',
			name: 'Prev Slide',
			style: { text: `◀ PREV\\n${v('slide_position')}`, size: '14', color: WHITE, bgcolor: SLATE_BG },
			steps: [{ down: [{ actionId: 'slide_previous', options: { crossDeck: true } }], up: [] }],
			feedbacks: [
				{
					feedbackId: 'slide_boundary',
					options: { boundary: 'first_slide' },
					style: { bgcolor: DARK_BG, color: combineRgb(95, 98, 110) },
				},
			],
		}),
		add('mini_next_slide', {
			type: 'simple',
			name: 'Next Slide (Section Color)',
			style: {
				text: `NEXT ▶\\n${v('section_name')}\\n${v('slide_position')}`,
				size: '14',
				color: WHITE,
				bgcolor: SLATE_BG,
			},
			steps: [{ down: [{ actionId: 'slide_next', options: { crossDeck: true } }], up: [] }],
			feedbacks: [{ feedbackId: 'slide_section_color', options: {} }],
		}),
		add('mini_next_deck', {
			type: 'simple',
			name: 'Next Deck',
			style: { text: `DECK ▶\\n${v('deck_position')}`, size: '14', color: WHITE, bgcolor: SLATE_BG },
			steps: [{ down: [{ actionId: 'deck_next', options: { jumpToFirst: true } }], up: [] }],
			feedbacks: [
				{
					feedbackId: 'slide_boundary',
					options: { boundary: 'last_deck' },
					style: { bgcolor: DARK_BG, color: combineRgb(95, 98, 110) },
				},
			],
		}),
		add('mini_clear_fg_aud', {
			type: 'simple',
			name: 'Audience Clear Foreground',
			style: { text: 'CLEAR\\nFG\\nAUD', size: '14', color: WHITE, bgcolor: DARK_BG },
			steps: [
				{ down: [{ actionId: 'display_clear_foreground', options: { screen: 'Audience', mode: 'toggle' } }], up: [] },
			],
			feedbacks: [
				{
					feedbackId: 'display_clear_foreground',
					options: { screen: 'Audience' },
					style: { bgcolor: RED, color: WHITE, text: 'FG OFF\\nAUD' },
				},
			],
		}),
		add('mini_clear_bg_aud', {
			type: 'simple',
			name: 'Audience Clear Background',
			style: { text: 'CLEAR\\nBG\\nAUD', size: '14', color: WHITE, bgcolor: DARK_BG },
			steps: [
				{ down: [{ actionId: 'display_clear_background', options: { screen: 'Audience', mode: 'toggle' } }], up: [] },
			],
			feedbacks: [
				{
					feedbackId: 'display_clear_background',
					options: { screen: 'Audience' },
					style: { bgcolor: RED, color: WHITE, text: 'BG OFF\\nAUD' },
				},
			],
		}),
		add('mini_lock_aud', {
			type: 'simple',
			name: 'Lock Audience Display',
			style: { text: 'LOCK\\nAUD', size: '14', color: WHITE, bgcolor: DARK_BG },
			steps: [{ down: [{ actionId: 'display_lock', options: { screen: 'Audience', mode: 'toggle' } }], up: [] }],
			feedbacks: [
				{
					feedbackId: 'display_locked',
					options: { screen: 'Audience' },
					style: { bgcolor: AMBER, color: WHITE, text: 'LOCKED\\nAUD' },
				},
			],
		}),
	]
	sections.push({
		id: 'compact_mini',
		name: 'Compact 6-Key Pack (Stream Deck Mini)',
		description: 'Drop these 6 buttons onto a single Stream Deck Mini page for full live show control.',
		definitions: miniIds,
	})

	// ── 2. Slide & Section Navigation ─────────────────────────────────────────
	const navIds: string[] = [
		add('nav_prev_slide', {
			type: 'simple',
			name: 'Previous Slide',
			style: { text: '◀ PREV\\nSLIDE', size: '14', color: WHITE, bgcolor: SLATE_BG },
			steps: [{ down: [{ actionId: 'slide_previous', options: { crossDeck: true } }], up: [] }],
			feedbacks: [],
		}),
		add('nav_next_slide', {
			type: 'simple',
			name: 'Next Slide',
			style: { text: 'NEXT ▶\\nSLIDE', size: '14', color: WHITE, bgcolor: SLATE_BG },
			steps: [{ down: [{ actionId: 'slide_next', options: { crossDeck: true } }], up: [] }],
			feedbacks: [{ feedbackId: 'slide_section_color', options: {} }],
		}),
		add('nav_first_slide', {
			type: 'simple',
			name: 'First Slide',
			style: { text: '⏮ FIRST\\nSLIDE', size: '14', color: WHITE, bgcolor: DARK_BG },
			steps: [{ down: [{ actionId: 'slide_jump', options: { mode: 'first', index: 1 } }], up: [] }],
			feedbacks: [],
		}),
		add('nav_last_slide', {
			type: 'simple',
			name: 'Last Slide',
			style: { text: 'LAST ⏭\\nSLIDE', size: '14', color: WHITE, bgcolor: DARK_BG },
			steps: [{ down: [{ actionId: 'slide_jump', options: { mode: 'last', index: 1 } }], up: [] }],
			feedbacks: [],
		}),
		add('nav_blank', {
			type: 'simple',
			name: 'Jump to Blank Slide',
			style: { text: 'BLANK\\nSLIDE', size: '14', color: WHITE, bgcolor: DARK_BG },
			steps: [
				{ down: [{ actionId: 'slide_jump_blank', options: { fallbackClearScreen: 'Audience' } }], up: [] },
			],
			feedbacks: [],
		}),
		add('nav_status', {
			type: 'simple',
			name: 'Live Slide Status Monitor',
			style: {
				text: `${v('section_name')}\\n${v('slide_position')}\\n${v('slide_text')}`,
				size: 'auto',
				color: WHITE,
				bgcolor: DARK_BG,
			},
			steps: [],
			feedbacks: [{ feedbackId: 'slide_section_color', options: {} }],
		}),
	]

	const sectionSlugs = uniqueSlugs(state.show.sections, (s) => s.name, 'section')
	for (let i = 0; i < state.show.sections.length; i++) {
		const sec = state.show.sections[i]
		const bg = parseHexColor(sec.color, 0x2d2d2d)
		const fg = contrastTextColor(bg)
		navIds.push(
			add(`sec_${sectionSlugs[i]}`, {
				type: 'simple',
				name: `Jump to ${sec.name}`,
				style: { text: sec.name, size: 'auto', color: fg, bgcolor: bg },
				steps: [{ down: [{ actionId: 'slide_jump_section', options: { section: sec.name } }], up: [] }],
				feedbacks: [
					{
						feedbackId: 'section_active',
						options: { section: sec.name },
						style: { color: WHITE, bgcolor: ORANGE },
					},
				],
			}),
		)
	}

	sections.push({
		id: 'navigation',
		name: 'Slide & Section Navigation',
		definitions: navIds,
	})

	// ── 3. Service / Show & Deck Playlist ─────────────────────────────────────
	const showIds: string[] = [
		add('show_prev', {
			type: 'simple',
			name: 'Previous Show (Last Deck)',
			style: { text: `◀ PREV\\nSHOW\\n${v('show_position')}`, size: '14', color: WHITE, bgcolor: SLATE_BG },
			steps: [
				{ down: [{ actionId: 'show_previous', options: { targetDeck: 'last', jumpToFirstSlide: true } }], up: [] },
			],
			feedbacks: [
				{
					feedbackId: 'slide_boundary',
					options: { boundary: 'first_show' },
					style: { bgcolor: DARK_BG, color: combineRgb(95, 98, 110) },
				},
			],
		}),
		add('show_next', {
			type: 'simple',
			name: 'Next Show (First Deck)',
			style: { text: `NEXT ▶\\nSHOW\\n${v('show_position')}`, size: '14', color: WHITE, bgcolor: SLATE_BG },
			steps: [{ down: [{ actionId: 'show_next', options: { jumpToFirstSlide: true } }], up: [] }],
			feedbacks: [
				{
					feedbackId: 'slide_boundary',
					options: { boundary: 'last_show' },
					style: { bgcolor: DARK_BG, color: combineRgb(95, 98, 110) },
				},
			],
		}),
		add('show_unload_current', {
			type: 'simple',
			name: 'Unload Current Show',
			style: { text: 'UNLOAD\\nSHOW', size: '14', color: WHITE, bgcolor: combineRgb(70, 20, 20) },
			steps: [{ down: [{ actionId: 'show_unload', options: { mode: 'current', name: '' } }], up: [] }],
			feedbacks: [],
		}),
	]
	for (const s of state.show.loadedShows ?? []) {
		showIds.push(
			add(`show_pick_${s.index}`, {
				type: 'simple',
				name: `Show ${s.index}: ${s.name}`,
				style: { text: `SHOW ${s.index}\\n${s.name}`, size: 'auto', color: WHITE, bgcolor: DARK_BG },
				steps: [{ down: [{ actionId: 'show_select', options: { show: s.name, targetDeck: 'first' } }], up: [] }],
				feedbacks: [
					{
						feedbackId: 'show_active',
						options: { show: s.name },
						style: { bgcolor: ORANGE, color: combineRgb(0, 0, 0) },
					},
				],
			}),
		)
	}
	sections.push({
		id: 'shows',
		name: 'Multi-Show / Conference Services',
		description: 'Jump between loaded shows, select loaded segments, or unload the active show.',
		definitions: showIds,
	})

	const deckIds: string[] = [
		add('deck_prev', {
			type: 'simple',
			name: 'Previous Deck',
			style: { text: '◀ PREV\\nDECK', size: '14', color: WHITE, bgcolor: SLATE_BG },
			steps: [{ down: [{ actionId: 'deck_previous', options: { jumpToFirst: true } }], up: [] }],
			feedbacks: [],
		}),
		add('deck_next', {
			type: 'simple',
			name: 'Next Deck',
			style: { text: 'NEXT ▶\\nDECK', size: '14', color: WHITE, bgcolor: SLATE_BG },
			steps: [{ down: [{ actionId: 'deck_next', options: { jumpToFirst: true } }], up: [] }],
			feedbacks: [],
		}),
	]
	for (const d of state.show.decks) {
		deckIds.push(
			add(`deck_pick_${d.index}`, {
				type: 'simple',
				name: `Deck ${d.index}: ${d.name}`,
				style: { text: `${d.index}. ${d.name}`, size: 'auto', color: WHITE, bgcolor: DARK_BG },
				steps: [{ down: [{ actionId: 'deck_select', options: { deck: String(d.index), slideIndex: 1 } }], up: [] }],
				feedbacks: [
					{
						feedbackId: 'deck_active',
						options: { deck: String(d.index) },
						style: { bgcolor: ORANGE, color: combineRgb(0, 0, 0) },
					},
				],
			}),
		)
	}
	sections.push({
		id: 'decks',
		name: 'Service & Deck Selection',
		definitions: deckIds,
	})

	// ── 4. Per-Display Clear Foreground, Clear Background & Lock ──────────────
	const displayIds: string[] = [
		add('disp_blackout_all', {
			type: 'simple',
			name: 'Blackout All Displays',
			style: { text: 'BLACKOUT\\nALL', size: '14', color: WHITE, bgcolor: combineRgb(127, 29, 29) },
			steps: [{ down: [{ actionId: 'display_blackout_restore', options: { screen: 'all', mode: 'blackout' } }], up: [] }],
			feedbacks: [],
		}),
		add('disp_restore_all', {
			type: 'simple',
			name: 'Restore All Displays',
			style: { text: 'RESTORE\\nALL', size: '14', color: WHITE, bgcolor: combineRgb(20, 83, 45) },
			steps: [{ down: [{ actionId: 'display_blackout_restore', options: { screen: 'all', mode: 'restore' } }], up: [] }],
			feedbacks: [],
		}),
	]

	const displayList =
		state.displays.length > 0
			? state.displays.map((d) => d.name)
			: ['Audience', 'Stage']

	const displaySlugs = uniqueSlugs(displayList, (n) => n, 'display')
	for (let i = 0; i < displayList.length; i++) {
		const screenName = displayList[i]
		const slug = displaySlugs[i]
		displayIds.push(
			add(`disp_${slug}_fg`, {
				type: 'simple',
				name: `${screenName}: Clear Foreground`,
				style: { text: `${screenName}\\nCLEAR FG`, size: '14', color: WHITE, bgcolor: DARK_BG },
				steps: [
					{ down: [{ actionId: 'display_clear_foreground', options: { screen: screenName, mode: 'toggle' } }], up: [] },
				],
				feedbacks: [
					{
						feedbackId: 'display_clear_foreground',
						options: { screen: screenName },
						style: { bgcolor: RED, color: WHITE, text: `${screenName}\\nFG OFF` },
					},
				],
			}),
			add(`disp_${slug}_bg`, {
				type: 'simple',
				name: `${screenName}: Clear Background`,
				style: { text: `${screenName}\\nCLEAR BG`, size: '14', color: WHITE, bgcolor: DARK_BG },
				steps: [
					{ down: [{ actionId: 'display_clear_background', options: { screen: screenName, mode: 'toggle' } }], up: [] },
				],
				feedbacks: [
					{
						feedbackId: 'display_clear_background',
						options: { screen: screenName },
						style: { bgcolor: RED, color: WHITE, text: `${screenName}\\nBG OFF` },
					},
				],
			}),
			add(`disp_${slug}_lock`, {
				type: 'simple',
				name: `${screenName}: Lock Display`,
				style: { text: `${screenName}\\nLOCK`, size: '14', color: WHITE, bgcolor: DARK_BG },
				steps: [{ down: [{ actionId: 'display_lock', options: { screen: screenName, mode: 'toggle' } }], up: [] }],
				feedbacks: [
					{
						feedbackId: 'display_locked',
						options: { screen: screenName },
						style: { bgcolor: AMBER, color: WHITE, text: `${screenName}\\nLOCKED` },
					},
				],
			}),
			add(`disp_${slug}_identify`, {
				type: 'simple',
				name: `${screenName}: Identify`,
				style: { text: `${screenName}\\nIDENTIFY`, size: '14', color: WHITE, bgcolor: SLATE_BG },
				steps: [{ down: [{ actionId: 'display_identify', options: { screen: screenName } }], up: [] }],
				feedbacks: [],
			}),
		)
	}

	sections.push({
		id: 'displays',
		name: 'Per-Display Controls (Clear FG / BG / Lock)',
		definitions: displayIds,
	})

	// ── 5. Presentation Live Control (Press-Twice Safety) ─────────────────────
	const liveIds: string[] = [
		add('pres_start', {
			type: 'simple',
			name: 'Start Presentation',
			style: { text: 'START\\nSHOW', size: '14', color: WHITE, bgcolor: DARK_BG },
			steps: [{ down: [{ actionId: 'presentation_start', options: {} }], up: [] }],
			feedbacks: [
				{
					feedbackId: 'presentation_live',
					options: {},
					style: { bgcolor: GREEN, color: WHITE, text: 'LIVE' },
				},
			],
		}),
		add('pres_stop', {
			type: 'simple',
			name: 'Stop Presentation (Press Twice)',
			style: { text: 'STOP\\nSHOW\\n(2x)', size: '14', color: WHITE, bgcolor: combineRgb(70, 20, 20) },
			steps: [{ down: [{ actionId: 'presentation_stop', options: { bypassPressTwice: false } }], up: [] }],
			feedbacks: [
				{
					feedbackId: 'presentation_stop_armed',
					options: {},
					style: { bgcolor: RED, color: WHITE, text: 'CONFIRM\\nSTOP!' },
				},
			],
		}),
		add('pres_toggle', {
			type: 'simple',
			name: 'Toggle Live (Press Twice to Stop)',
			style: { text: `SHOW\\n${v('is_live')}`, size: '14', color: WHITE, bgcolor: DARK_BG },
			steps: [{ down: [{ actionId: 'presentation_toggle', options: { bypassPressTwice: false } }], up: [] }],
			feedbacks: [
				{
					feedbackId: 'presentation_live',
					options: {},
					style: { bgcolor: GREEN, color: WHITE, text: 'LIVE\\n(2x STOP)' },
				},
				{
					feedbackId: 'presentation_stop_armed',
					options: {},
					style: { bgcolor: RED, color: WHITE, text: 'PRESS\\nAGAIN!' },
				},
			],
		}),
	]
	sections.push({
		id: 'presentation',
		name: 'Presentation Live Control',
		definitions: liveIds,
	})

	// ── 6. Timers & Clocks ────────────────────────────────────────────────────
	const timerIds: string[] = [
		add('tmr_start_all', {
			type: 'simple',
			name: 'Start All Timers',
			style: { text: 'START\\nALL TMR', size: '14', color: WHITE, bgcolor: DARK_BG },
			steps: [{ down: [{ actionId: 'timer_all', options: { action: 'startAll' } }], up: [] }],
			feedbacks: [],
		}),
		add('tmr_stop_all', {
			type: 'simple',
			name: 'Stop All Timers',
			style: { text: 'STOP\\nALL TMR', size: '14', color: WHITE, bgcolor: DARK_BG },
			steps: [{ down: [{ actionId: 'timer_all', options: { action: 'stopAll' } }], up: [] }],
			feedbacks: [],
		}),
		add('tmr_reset_all', {
			type: 'simple',
			name: 'Reset All Timers',
			style: { text: 'RESET\\nALL TMR', size: '14', color: WHITE, bgcolor: DARK_BG },
			steps: [{ down: [{ actionId: 'timer_all', options: { action: 'resetAll' } }], up: [] }],
			feedbacks: [],
		}),
	]

	for (const t of state.timers.timers) {
		const timerRef = t.name.trim() || t.id
		timerIds.push(
			add(`tmr_${t.index}_toggle`, {
				type: 'simple',
				name: `Timer ${t.index}: ${t.name} (Toggle + Readout)`,
				style: {
					text: `${v(`timer_${t.index}_name`)}\\n${v(`timer_${t.index}_time`)}`,
					size: '14',
					color: WHITE,
					bgcolor: DARK_BG,
				},
				steps: [{ down: [{ actionId: 'timer_control', options: { timer: timerRef, action: 'toggle' } }], up: [] }],
				feedbacks: [
					{
						feedbackId: 'timer_state',
						options: { timer: timerRef, state: 'running' },
						style: { bgcolor: GREEN, color: WHITE },
					},
					{
						feedbackId: 'timer_state',
						options: { timer: timerRef, state: 'expired' },
						style: { bgcolor: RED, color: WHITE },
					},
				],
			}),
			add(`tmr_${t.index}_reset`, {
				type: 'simple',
				name: `Timer ${t.index}: Reset ${t.name}`,
				style: { text: `RESET\\n${t.name}`, size: 'auto', color: WHITE, bgcolor: SLATE_BG },
				steps: [{ down: [{ actionId: 'timer_control', options: { timer: timerRef, action: 'reset' } }], up: [] }],
				feedbacks: [],
			}),
		)
		if (t.type === 'countdownDuration') {
			timerIds.push(
				add(`tmr_${t.index}_plus1m`, {
					type: 'simple',
					name: `Timer ${t.index}: +1 min (${t.name})`,
					style: { text: `+1 MIN\\n${t.name}`, size: 'auto', color: WHITE, bgcolor: SLATE_BG },
					steps: [{ down: [{ actionId: 'timer_adjust', options: { timer: timerRef, deltaSeconds: 60 } }], up: [] }],
					feedbacks: [],
				}),
				add(`tmr_${t.index}_minus1m`, {
					type: 'simple',
					name: `Timer ${t.index}: -1 min (${t.name})`,
					style: { text: `-1 MIN\\n${t.name}`, size: 'auto', color: WHITE, bgcolor: SLATE_BG },
					steps: [{ down: [{ actionId: 'timer_adjust', options: { timer: timerRef, deltaSeconds: -60 } }], up: [] }],
					feedbacks: [],
				}),
			)
		}
	}

	sections.push({
		id: 'timers',
		name: 'Timers & Clocks',
		definitions: timerIds,
	})

	// ── 7. Transitions & Backgrounds ──────────────────────────────────────────
	const transIds: string[] = []
	for (const tr of TRANSITION_CHOICES) {
		const idStr = String(tr.id)
		transIds.push(
			add(`trans_${slugify(idStr)}`, {
				type: 'simple',
				name: `Transition: ${tr.label}`,
				style: { text: `TRANS\\n${tr.label}`, size: '14', color: WHITE, bgcolor: DARK_BG },
				steps: [{ down: [{ actionId: 'transition_set_type', options: { type: idStr } }], up: [] }],
				feedbacks: [
					{
						feedbackId: 'transition_type_active',
						options: { type: idStr },
						style: { bgcolor: ORANGE, color: combineRgb(0, 0, 0) },
					},
				],
			}),
		)
	}
	transIds.push(
		add('bg_clear_media', {
			type: 'simple',
			name: 'Clear Deck Background Media',
			style: { text: 'CLEAR\\nDECK BG', size: '14', color: WHITE, bgcolor: DARK_BG },
			steps: [{ down: [{ actionId: 'background_set', options: { media: '' } }], up: [] }],
			feedbacks: [],
		}),
	)

	sections.push({
		id: 'transitions',
		name: 'Transitions & Backgrounds',
		definitions: transIds,
	})

	return { sections, presets }
}
