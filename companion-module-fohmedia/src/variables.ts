import type { CompanionVariableDefinitions, CompanionVariableValues } from '@companion-module/base'
import { computeTimerDisplay, stripHtmlToPlainText, uniqueSlugs, type FullState } from './state.js'

export function getVariableDefinitions(state: FullState): CompanionVariableDefinitions {
	const defs: CompanionVariableDefinitions = {
		is_live: { name: 'Presentation Live (LIVE / OFF)' },
		stop_armed: { name: 'Stop Presentation Armed (YES / NO)' },
		show_name: { name: 'Active Service / Show Name' },
		show_index: { name: 'Active Show Index (1-based)' },
		show_count: { name: 'Total Loaded Shows' },
		show_position: { name: 'Show Position (e.g. 1/3)' },
		show_progress: { name: 'Active Show Setlist Progress' },
		loaded_shows: { name: 'Loaded Shows List' },
		deck_name: { name: 'Active Deck Name' },
		deck_index: { name: 'Active Deck Index (1-based)' },
		deck_count: { name: 'Total Decks in Service' },
		deck_position: { name: 'Deck Position (e.g. 2/6)' },
		active_arrangement: { name: 'Active Arrangement Name' },
		background_media: { name: 'Active Deck Background Media' },
		slide_index: { name: 'Active Slide Index (1-based)' },
		slide_count: { name: 'Total Slides in Active Deck' },
		slide_position: { name: 'Slide Position (e.g. 3/12)' },
		slide_text: { name: 'Active Slide Text (First Line)' },
		slide_text_full: { name: 'Active Slide Text (Full)' },
		next_slide_text: { name: 'Next Slide Text (First Line)' },
		section_name: { name: 'Active Section / Component Name' },
		next_section_name: { name: 'Next Section / Component Name' },
		section_slide_position: { name: 'Section Slide Position (e.g. 1/4)' },
		transition_type: { name: 'Active Transition Type' },
		transition_duration_ms: { name: 'Active Transition Duration (ms)' },
	}

	const displaySlugs = uniqueSlugs(state.displays, (d) => d.name, 'display')
	for (let i = 0; i < state.displays.length; i++) {
		const d = state.displays[i]
		const slug = displaySlugs[i]
		defs[`display_${slug}_state`] = { name: `Display "${d.name}" Output State` }
		defs[`display_${slug}_fg_cleared`] = { name: `Display "${d.name}" Foreground Cleared` }
		defs[`display_${slug}_bg_cleared`] = { name: `Display "${d.name}" Background Cleared` }
		defs[`display_${slug}_locked`] = { name: `Display "${d.name}" Locked` }
		defs[`display_${slug}_web_clients`] = { name: `Display "${d.name}" Web Viewers` }
	}

	for (const t of state.timers.timers) {
		defs[`timer_${t.index}_name`] = { name: `Timer ${t.index} Name` }
		defs[`timer_${t.index}_time`] = { name: `Timer ${t.index} Time Readout` }
		defs[`timer_${t.index}_state`] = { name: `Timer ${t.index} State` }
		defs[`timer_${t.index}_negative`] = { name: `Timer ${t.index} Expired / Overtime` }
	}

	return defs
}

export function getVariableValues(state: FullState, nowMs = Date.now()): CompanionVariableValues {
	const vals: CompanionVariableValues = {
		is_live: state.presentation.isRunning ? 'LIVE' : 'OFF',
		stop_armed: state.presentation.stopArmed ? 'YES' : 'NO',
		show_name: state.show.showName,
		show_index: state.show.showIndex,
		show_count: state.show.showCount,
		show_position: state.show.showCount > 0 ? `${state.show.showIndex}/${state.show.showCount}` : '-',
		show_progress: stripHtmlToPlainText(state.show.showProgress),
		loaded_shows: (state.show.loadedShows ?? []).map((s) => s.name).join(', '),
		deck_name: state.show.deckName,
		deck_index: state.show.deckIndex,
		deck_count: state.show.deckCount,
		deck_position: state.show.deckCount > 0 ? `${state.show.deckIndex}/${state.show.deckCount}` : '-',
		active_arrangement: state.show.activeArrangement,
		background_media: state.show.globalBackgroundMedia || 'None',
		slide_index: state.slide.slideIndex,
		slide_count: state.slide.slideCount,
		slide_position: state.slide.slideCount > 0 ? `${state.slide.slideIndex}/${state.slide.slideCount}` : '-',
		slide_text: state.slide.slideFirstLine,
		slide_text_full: state.slide.slideText,
		next_slide_text: state.slide.nextSlideFirstLine,
		section_name: state.slide.sectionName,
		next_section_name: state.slide.nextSectionName,
		section_slide_position:
			state.slide.groupSlideCount > 0 ? `${state.slide.groupSlideIndex}/${state.slide.groupSlideCount}` : '-',
		transition_type: state.transition.type,
		transition_duration_ms: state.transition.durationMs,
	}

	const displaySlugs = uniqueSlugs(state.displays, (d) => d.name, 'display')
	for (let i = 0; i < state.displays.length; i++) {
		const d = state.displays[i]
		const slug = displaySlugs[i]
		vals[`display_${slug}_state`] = d.outputState.toUpperCase()
		vals[`display_${slug}_fg_cleared`] = d.clearForeground ? 'CLEARED' : 'ON'
		vals[`display_${slug}_bg_cleared`] = d.clearBackground ? 'CLEARED' : 'ON'
		vals[`display_${slug}_locked`] = d.locked ? 'LOCKED' : 'LIVE'
		vals[`display_${slug}_web_clients`] = d.webClients
	}

	for (const t of state.timers.timers) {
		const computed = computeTimerDisplay(t, state.timers, nowMs)
		vals[`timer_${t.index}_name`] = t.name
		vals[`timer_${t.index}_time`] = computed.text
		vals[`timer_${t.index}_state`] = computed.state.toUpperCase()
		vals[`timer_${t.index}_negative`] = computed.isNegative ? 'YES' : 'NO'
	}

	return vals
}

export function getTimerVariableValues(state: FullState, nowMs = Date.now()): CompanionVariableValues {
	const vals: CompanionVariableValues = {}
	for (const t of state.timers.timers) {
		const computed = computeTimerDisplay(t, state.timers, nowMs)
		vals[`timer_${t.index}_time`] = computed.text
		vals[`timer_${t.index}_state`] = computed.state.toUpperCase()
		vals[`timer_${t.index}_negative`] = computed.isNegative ? 'YES' : 'NO'
	}
	return vals
}
