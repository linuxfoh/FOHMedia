import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'
import { WebSocketServer } from 'ws'

import { FohMediaClient } from '../dist/client.js'
import {
	createEmptyState,
	computeSchemaFingerprint,
	computeTimerDisplay,
	uniqueSlugs,
} from '../dist/state.js'
import { getActions } from '../dist/actions.js'
import { getFeedbacks } from '../dist/feedbacks.js'
import { getVariableDefinitions, getVariableValues } from '../dist/variables.js'
import { getPresetBundle } from '../dist/presets.js'
import FohMediaInstance, { UpgradeScripts } from '../dist/main.js'

const __dirname = path.dirname(fileURLToPath(import.meta.url))
const moduleRoot = path.resolve(__dirname, '..')

// 1. Validate Companion 4.3.2 API 2.0 manifest & exports
const manifestPath = path.join(moduleRoot, 'companion', 'manifest.json')
const manifest = JSON.parse(fs.readFileSync(manifestPath, 'utf8'))
assert.equal(manifest.type, 'connection', 'manifest.type must be "connection"')
assert.equal(manifest.runtime.type, 'node22', 'manifest.runtime.type must be "node22"')
assert.equal(manifest.runtime.api, 'nodejs-ipc', 'manifest.runtime.api must be "nodejs-ipc"')
assert.ok(manifest.runtime.apiVersion.startsWith('2.0.'), `Expected API 2.0.x, got ${manifest.runtime.apiVersion}`)
const entrypointAbs = path.resolve(path.dirname(manifestPath), manifest.runtime.entrypoint)
assert.ok(fs.existsSync(entrypointAbs), `Entrypoint does not exist: ${entrypointAbs}`)
assert.equal(typeof FohMediaInstance, 'function', 'Default export must be FohMediaInstance class')
assert.ok(Array.isArray(UpgradeScripts), 'UpgradeScripts must be an array')
console.log('PASS: Companion 4.3.2 API 2.0 manifest & exports valid')

// 2. Spin up a faithful mock FOHMedia ControlServer on an ephemeral port to verify WS client + auth + actions + feedbacks + presets
const TOKEN = 'pin-2026'
const mockState = {
	presentation: { isRunning: true, stopArmed: false, stopArmedExpiresAt: 0 },
	slide: {
		slideIndex: 2,
		slideCount: 4,
		slideText: 'Amazing grace\nhow sweet the sound',
		slideFirstLine: 'Amazing grace',
		nextSlideText: 'That saved a wretch like me',
		nextSlideFirstLine: 'That saved a wretch like me',
		sectionName: 'Chorus',
		nextSectionName: 'Verse 2',
		sectionColor: '#d8005a',
		groupSlideIndex: 1,
		groupSlideCount: 2,
		hasForegroundImage: false,
		isFirstSlide: false,
		isLastSlide: false,
	},
	show: {
		showName: '2026-12-06 BROOKE',
		showIndex: 1,
		showCount: 2,
		isFirstShow: true,
		isLastShow: false,
		loadedShows: [
			{ index: 1, name: '2026-12-06 BROOKE', deckCount: 2, isActive: true },
			{ index: 2, name: '2026-08-16 DALLAS', deckCount: 2, isActive: false },
		],
		availableShows: [
			{ title: '2026-12-06 BROOKE', path: '/shows/2026-12-06_BROOKE.fohs' },
			{ title: '2026-08-16 DALLAS', path: '/shows/2026-08-16_DALLAS.fohs' },
			{ title: 'Conference Keynote Day 1', path: '/shows/Conference_Keynote_Day_1.fohs' },
		],
		deckName: 'Amazing Grace',
		deckIndex: 1,
		deckCount: 3,
		showProgress: 'Amazing Grace',
		isFirstDeck: true,
		isLastDeck: false,
		activeArrangement: 'Default',
		globalBackgroundMedia: 'motion.mp4',
		decks: [
			{ index: 1, name: 'Amazing Grace', showName: 'Sunday Service', isActive: true },
			{ index: 2, name: 'Announcements', showName: 'Sunday Service', isActive: false },
		],
		sections: [
			{ name: 'Verse 1', firstSlideIndex: 1, color: '#0072c6' },
			{ name: 'Chorus', firstSlideIndex: 2, color: '#d8005a' },
		],
		arrangements: ['Default', 'Acoustic'],
	},
	displays: [
		{
			id: 'aud',
			name: 'Audience',
			outputState: 'live',
			clearForeground: false,
			clearBackground: false,
			locked: false,
			webClients: 1,
			castTargetCount: 0,
		},
		{
			id: 'stg',
			name: 'Stage',
			outputState: 'live',
			clearForeground: false,
			clearBackground: false,
			locked: false,
			webClients: 2,
			castTargetCount: 1,
		},
	],
	timers: {
		serverEpochMs: Date.now(),
		timers: [
			{
				id: 't1',
				index: 1,
				name: 'Service Countdown',
				type: 'countdownDuration',
				state: 'running',
				durationMs: 300000,
				accumulatedMs: 0,
				lastStartTimeEpoch: Date.now() - 5000,
				endEpochMs: Date.now() + 295000,
				currentString: '04:55',
				isNegative: false,
			},
		],
	},
	transition: { type: 'Dissolve', durationMs: 500 },
	media: { images: ['bg.png'], videos: ['motion.mp4'] },
}

const wss = new WebSocketServer({ host: '127.0.0.1', port: 0 })
await new Promise((resolve) => wss.once('listening', resolve))
const { port } = wss.address()

const receivedCommands = []
wss.on('connection', (ws, req) => {
	const auth = req.headers.authorization || ''
	if (auth !== `Bearer ${TOKEN}`) {
		ws.send(JSON.stringify({ type: 'auth_result', ok: false, error: 'Invalid authentication token' }))
		ws.close(4001, 'Invalid token')
		return
	}
	ws.send(JSON.stringify({ type: 'hello', protocolVersion: 1, app: 'FOHMedia', authenticated: true }))
	ws.send(JSON.stringify({ type: 'event', event: 'state.full', data: mockState }))
	ws.on('message', (raw) => {
		const msg = JSON.parse(raw.toString('utf8'))
		if (msg.type === 'ping') {
			ws.send(JSON.stringify({ type: 'pong', ts: Date.now() }))
			return
		}
		receivedCommands.push({ cmd: msg.cmd, params: msg.params })
		if (msg.cmd === 'display.toggleClearForeground') {
			const d = mockState.displays.find((x) => x.name === msg.params.screen)
			if (d) d.clearForeground = !d.clearForeground
			ws.send(JSON.stringify({ type: 'event', event: 'state.displays', data: { displays: mockState.displays } }))
		}
		if (msg.cmd === 'presentation.stop') {
			if (!mockState.presentation.stopArmed && !msg.params.confirm) {
				mockState.presentation.stopArmed = true
			} else {
				mockState.presentation.stopArmed = false
				mockState.presentation.isRunning = false
			}
			ws.send(JSON.stringify({ type: 'event', event: 'state.presentation', data: mockState.presentation }))
		}
		ws.send(JSON.stringify({ type: 'response', id: msg.id, ok: true, data: {} }))
	})
})

try {
	const state = createEmptyState()
	let gotFullState = false
	let connStatus = 'disconnected'

	const client = new FohMediaClient({
		onConnectionState: (s) => {
			connStatus = s
		},
		onEvent: (eventName, data) => {
			if (eventName === 'state.full') {
				Object.assign(state, data)
				state.timers = { ...data.timers, receivedAtMs: Date.now() }
				gotFullState = true
			} else if (eventName === 'state.displays') {
				state.displays = data.displays
			} else if (eventName === 'state.presentation') {
				state.presentation = data
			}
		},
		onLog: () => {},
	})

	client.connect('127.0.0.1', port, TOKEN, 1000)
	for (let i = 0; i < 40 && !gotFullState; i++) {
		await new Promise((r) => setTimeout(r, 25))
	}
	assert.equal(connStatus, 'connected', 'Client should authenticate and connect')
	assert.equal(gotFullState, true, 'Client should receive state.full')

	// Exercise Actions, Feedbacks, Variables, Presets
	const actions = getActions({ sendCommand: async (c, p) => { await client.sendCommand(c, p) } }, state)
	assert.ok(actions.display_clear_foreground, 'display_clear_foreground action missing')
	assert.ok(actions.display_clear_background, 'display_clear_background action missing')
	assert.ok(actions.display_lock, 'display_lock action missing')
	assert.ok(actions.presentation_stop, 'presentation_stop action missing')
	assert.ok(actions.show_next && actions.show_previous && actions.show_select && actions.show_load && actions.show_unload)
	assert.ok(actions.timer_set_target_time, 'timer_set_target_time action missing')

	await actions.timer_set_target_time.callback(
		{ options: { timer: 't1', time: '05:00:00 PM', autoStart: true } },
		{},
	)

	await actions.show_next.callback({ options: { jumpToFirstSlide: true } }, {})
	await actions.show_previous.callback({ options: { targetDeck: 'last', jumpToFirstSlide: true } }, {})
	await actions.show_load.callback({ options: { name: 'Conference Keynote Day 1', activate: true } }, {})
	await actions.show_unload.callback({ options: { mode: 'specific', name: '2026-08-16 DALLAS' } }, {})
	await actions.show_unload.callback({ options: { mode: 'current', name: '' } }, {})

	await actions.display_clear_foreground.callback({ options: { screen: 'Audience', mode: 'toggle' } }, {})
	await actions.presentation_stop.callback({ options: { bypassPressTwice: false } }, {})
	await new Promise((r) => setTimeout(r, 50))

	const feedbacks = getFeedbacks(state)
	assert.equal(feedbacks.show_active.callback({ options: { show: '2026-12-06 BROOKE' } }, {}), true)
	assert.equal(feedbacks.show_loaded.callback({ options: { name: '2026-08-16 DALLAS' } }, {}), true)
	assert.equal(feedbacks.show_loaded.callback({ options: { name: 'Conference Keynote Day 1' } }, {}), false)
	assert.equal(feedbacks.display_clear_foreground.callback({ options: { screen: 'Audience' } }, {}), true)
	assert.equal(feedbacks.presentation_stop_armed.callback({ options: {} }, {}), true)
	assert.equal(feedbacks.presentation_live.callback({ options: {} }, {}), true)
	const secStyle = feedbacks.slide_section_color.callback({ options: {} }, {})
	assert.equal(secStyle.bgcolor, 0xd8005a)

	// Second press stops presentation
	await actions.presentation_stop.callback({ options: { bypassPressTwice: false } }, {})
	await new Promise((r) => setTimeout(r, 50))
	assert.equal(feedbacks.presentation_live.callback({ options: {} }, {}), false)
	assert.equal(feedbacks.presentation_stop_armed.callback({ options: {} }, {}), false)

	// Variables & local epoch-anchored timer tick
	const varDefs = getVariableDefinitions(state)
	const varVals = getVariableValues(state)
	assert.ok(varDefs.slide_position && varDefs.display_audience_fg_cleared && varDefs.timer_1_time)
	assert.ok(varDefs.show_progress && varDefs.timer_1_negative, 'show_progress and timer_1_negative variables must exist')
	assert.equal(varVals.slide_position, '2/4')
	assert.equal(varVals.show_position, '1/2')
	assert.equal(varVals.show_progress, 'Amazing Grace')
	assert.equal(varVals.timer_1_negative, 'NO')
	assert.equal(varVals.display_audience_fg_cleared, 'CLEARED')
	assert.match(String(varVals.timer_1_time), /^04:5[0-9]$/)
	const tDisp = computeTimerDisplay(state.timers.timers[0], state.timers)
	assert.equal(tDisp.state, 'running')

	// F11: Schema fingerprint must ignore volatile runtime flags (clear/lock/webClients/timer state)
	// and detect real structural or connection-label changes
	const fpBase = computeSchemaFingerprint(state, 'fohmedia')
	state.displays[0].clearBackground = true
	state.displays[0].locked = true
	state.displays[0].webClients = 9
	state.timers.timers[0].state = 'stopped'
	assert.equal(computeSchemaFingerprint(state, 'fohmedia'), fpBase, 'Runtime state toggles must not trigger IPC schema rebuilds')
	assert.notEqual(computeSchemaFingerprint(state, 'foh_main'), fpBase, 'Connection label rename must trigger preset refresh')

	// F11: Slug deduplication for colliding display / section names ("Stage 1" vs "Stage-1")
	assert.deepEqual(uniqueSlugs(['Stage 1', 'Stage-1', '***'], (x) => x, 'display'), ['stage_1', 'stage_1_2', 'display_3'])
	const collideState = createEmptyState()
	collideState.displays = [
		{ id: '1', name: 'Stage 1', outputState: 'live', clearForeground: false, clearBackground: false, locked: false, webClients: 0, castTargetCount: 0 },
		{ id: '2', name: 'Stage-1', outputState: 'disabled', clearForeground: true, clearBackground: false, locked: false, webClients: 0, castTargetCount: 0 },
	]
	const collideDefs = getVariableDefinitions(collideState)
	const collideVals = getVariableValues(collideState)
	assert.ok(collideDefs.display_stage_1_state && collideDefs.display_stage_1_2_state)
	assert.equal(collideVals.display_stage_1_state, 'LIVE')
	assert.equal(collideVals.display_stage_1_2_state, 'DISABLED')
	const collidePresets = getPresetBundle(collideState, 'fohmedia').presets
	assert.ok(collidePresets.disp_stage_1_fg && collidePresets.disp_stage_1_2_fg)

	// Presets structure (Stream Deck Mini 6-key pack + dynamic shows/sections/displays/timers)
	const { sections, presets } = getPresetBundle(state, 'fohmedia')
	assert.ok(sections.length >= 8, 'Expected 8 preset sections')
	assert.equal(sections[0].id, 'compact_mini')
	assert.equal(sections[0].definitions.length, 6, 'Stream Deck Mini starter pack should have 6 buttons')
	assert.ok(presets.show_prev && presets.show_next && presets.show_unload_current && presets.show_pick_1)
	assert.ok(presets.disp_audience_fg && presets.disp_audience_bg && presets.disp_audience_lock)
	assert.ok(presets.sec_chorus && presets.deck_pick_1 && presets.tmr_1_toggle && presets.pres_stop)

	assert.ok(receivedCommands.some((r) => r.cmd === 'timer.setTargetTime' && r.params.time === '05:00:00 PM'))
	assert.ok(receivedCommands.some((r) => r.cmd === 'show.next'))
	assert.ok(receivedCommands.some((r) => r.cmd === 'show.previous' && r.params.targetDeck === 'last'))
	assert.ok(receivedCommands.some((r) => r.cmd === 'show.load' && r.params.name === 'Conference Keynote Day 1'))
	assert.ok(receivedCommands.some((r) => r.cmd === 'show.unload' && r.params.name === '2026-08-16 DALLAS'))
	assert.ok(receivedCommands.some((r) => r.cmd === 'show.unload' && !r.params.name))
	assert.ok(receivedCommands.some((r) => r.cmd === 'display.toggleClearForeground'))
	assert.equal(receivedCommands.filter((r) => r.cmd === 'presentation.stop').length, 2)

	client.disconnect()
	console.log('PASS: Companion plugin E2E (WS auth, actions, feedbacks, variables, presets, press-twice stop) all green!')
} finally {
	wss.close()
}
