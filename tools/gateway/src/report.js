// What a report may contain, which reports are about the same problem, and how an issue looks.
import { clean } from './clean.js'

export const MAX_BYTES = 48 * 1024
/**
 * Goes up when what players are told about sending changes. Form and consent 1 are from PortHub up to 0.6.0, which told players that logs
 * aren't sent: it's still taken, but only without them.
 */
export const CONSENT = 2

const line = (max) => ({ max, line: true })
const oneOf = (...values) => ({ values })
const COMMON = {
  v: oneOf(1, 2), consent: oneOf(1, CONSENT), kind: oneOf('play', 'problem'),
  id: { pattern: /^[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}$/ }, port: { pattern: /^[a-z0-9][a-z0-9._-]{0,79}$/ },
  release: line(100), app: line(30), model: line(100), android: line(20),
  chip: { ...line(60), optional: true }, gpu: { ...line(100), optional: true }, driver: { ...line(100), optional: true }, engine: { ...line(60), optional: true },
  words: { max: 4000, optional: true },
}
const PLAY = {
  result: oneOf('GREAT', 'PROBLEMS', 'STUCK', 'FAILS'), smooth: { ...oneOf('SMOOTH', 'UNEVEN', 'SLOW'), optional: true },
  problems: { list: ['CRASHES', 'GRAPHICS', 'SOUND', 'CONTROLS', 'SAVES', 'LOADING', 'ONLINE', 'TEXT'], optional: true },
}
const PROBLEM = {
  type: oneOf('setup', 'crash', 'graphics', 'sound', 'controls', 'saves', 'other'), abi: oneOf('arm64-v8a', 'armeabi-v7a', 'x86_64', 'x86'),
  step: { ...line(60), optional: true }, error: { ...line(500), optional: true }, stack: { max: 6000, optional: true },
}
/** The logs and details that go with a problem: what each is called in the issue, most useful first. The player can leave out any but the first two. */
const PARTS = {
  about: 'About', crash: 'Crash', runs: 'How the game closed', game: "The game's log", log: "PortHub's log", state: 'Settings and state', device: 'Device',
}
const PART_MAX = 20_000

export class Refused extends Error {}

/** Characters that hide text or turn its direction, and control characters other than a new line or a tab. */
const HIDDEN = /[\u0000-\u0008\u000b-\u001f\u007f-\u009f\u200b-\u200f\u2028-\u202e\u2060-\u2069\ufeff]/g

const tidy = (text) => clean(text.replace(/\r\n?/g, '\n').replace(HIDDEN, '')).trim()

/** The report with only the fields it may have, cleaned. Throws [Refused], whose message never repeats what was sent. */
export function read(input) {
  if (input === null || typeof input !== 'object' || Array.isArray(input)) throw new Refused('not a report')
  if (input.v !== input.consent) throw new Refused('consent is not right')
  const fields = { ...COMMON, ...(input.kind === 'play' ? PLAY : PROBLEM), ...(input.kind === 'problem' && input.consent === 2 && { parts: { parts: true, optional: true } }) }
  if (Object.keys(input).some((k) => !Object.hasOwn(fields, k))) throw new Refused('a field that is not known')
  const out = {}
  for (const [name, rule] of Object.entries(fields)) {
    const value = input[name]
    if (value === undefined || value === null || value === '') {
      if (rule.optional) continue
      throw new Refused(`${name} is missing`)
    }
    const wrong = new Refused(`${name} is not right`)
    if (rule.values) {
      if (!rule.values.includes(value)) throw wrong
      out[name] = value
    } else if (rule.parts) {
      if (typeof value !== 'object' || Array.isArray(value)) throw wrong
      const parts = {}
      for (const [id, text] of Object.entries(value)) {
        if (!Object.hasOwn(PARTS, id) || typeof text !== 'string' || text.length > PART_MAX) throw wrong
        const kept = tidy(text)
        if (kept) parts[id] = kept
      }
      if (Object.keys(parts).length) out[name] = parts
    } else if (rule.list) {
      if (!Array.isArray(value) || value.length > rule.list.length || new Set(value).size !== value.length || value.some((v) => !rule.list.includes(v))) throw wrong
      if (value.length) out[name] = value
    } else {
      if (typeof value !== 'string' || (rule.pattern ? !rule.pattern.test(value) : value.length > rule.max)) throw wrong
      if (rule.line && /[\r\n]/.test(value)) throw wrong
      const text = rule.pattern ? value : tidy(value).slice(0, rule.max)
      if (text) out[name] = text
      else if (!rule.optional) throw wrong
    }
  }
  return out
}

/** An error without what differs from one device or run to the next. */
const plain = (s) => (s ?? '').replace(/\[[^\]\n]*\]/g, '[]').replace(/(["'])[^"'\n]*\1/g, '""').replace(/0x[0-9a-f]+/gi, '#').replace(/\d+/g, '#').replace(/\s+/g, ' ').trim().toLowerCase()

/** The first places in the code a crash names, without line numbers or addresses. */
export function frames(stack) {
  return (stack ?? '').split('\n').map((l) => {
    const java = /^\s*at\s+([\w.$<>/]+)\(/.exec(l)
    if (java) return java[1]
    const native = /^\s*#\d+\s+pc\s+[0-9a-f]+\s+(.+?)(?:\s+\(offset [^)]*\))?(?:\s+\(([^)+]+).*)?$/i.exec(l)
    return native ? `${native[1].split('/').pop()} ${native[2] ?? ''}`.trim() : null
  }).filter(Boolean).slice(0, 5)
}

export async function problemId(r) {
  const same = JSON.stringify([r.type, r.port, plain(r.engine), r.abi, r.step ?? '', plain(r.error), frames(r.stack)])
  return hex(await crypto.subtle.digest('SHA-256', new TextEncoder().encode(same))).slice(0, 32)
}

export const hex = (buffer) => [...new Uint8Array(buffer)].map((b) => b.toString(16).padStart(2, '0')).join('')

/** "@" in a title would name somebody; the rest means nothing there. */
const titleText = (s) => s.replace(/@/g, '(at)').replace(/[`<>]/g, '').replace(/#(?=\d)/g, 'no. ').replace(/\s+/g, ' ').trim()
export const title = (r) => titleText(`[${r.type[0].toUpperCase()}${r.type.slice(1)}] ${r.port}: ${r.error ?? r.step ?? 'no error given'}`).slice(0, 140)

/** Shows [text] as it is: no link, picture, mention or hidden comment works inside, and it can't end the block early. */
export function block(text) {
  const longest = Math.max(2, ...[...text.matchAll(/`+/g)].map((m) => m[0].length))
  const fence = '`'.repeat(longest + 1)
  return `${fence}text\n${text.replace(/<!--/g, '< !--')}\n${fence}`
}

const START = '<!-- porthub:start -->'
const FINISH = '<!-- porthub:end -->'
export const mark = (id) => `<!-- porthub-problem:${id} -->`
const day = (ms) => new Date(ms).toISOString().slice(0, 10)

/** GitHub takes 65,536 characters. The rest is room for what a maintainer writes below. */
const ISSUE_MAX = 60_000

const device = (r) => [r.model, r.chip, r.gpu, r.driver && `driver: ${r.driver}`, `Android ${r.android}`].filter(Boolean).join(', ')

/** The logs of one report, folded in. They get [room] characters; what doesn't fit loses its start, because the end says why it stopped. */
function details(report, room) {
  const out = []
  for (const [id, name] of Object.entries(PARTS)) {
    let text = report.parts[id]
    if (!text) continue
    const left = room - 200
    if (left < 500) break
    if (text.length > left) text = `[start left out]\n${text.slice(-left)}`
    const part = `<details><summary>${name}</summary>\n\n${block(text)}\n\n</details>`
    out.push(part); room -= part.length
  }
  return out.join('\n\n')
}

/** [versions]: rows of problem_versions. [last]: the newest reports with when they came, newest first; only the newest one's parts are shown. */
export function issueBody(problem, versions, last) {
  const about = JSON.parse(problem.about)
  const facts = [
    `Port: ${problem.port}`, about.engine && `Engine: ${about.engine}`, `CPU type: ${about.abi}`, about.step && `Step: ${about.step}`, about.error && `Error: ${about.error}`,
    `Reports: ${problem.count}`, `First: ${day(problem.first)}`, `Last: ${day(problem.last)}`,
  ].filter(Boolean).join('\n')
  const seen = versions.map((v) => `${v.count} x ${v.release}, PortHub ${v.app}, Android ${v.android}`).join('\n')
  const devices = [...new Set(last.map(device))].join('\n')
  const words = last.filter((r) => r.words).slice(0, 3).map((r) => `${day(r.made)}, ${device(r)}:\n${r.words}`)
  const newest = last.find((r) => r.parts)
  const body = [
    mark(problem.id), START, 'Players sent this from PortHub. The part up to the end mark is rewritten when more arrive; write below it.', block(facts),
    about.stack && `First lines of the crash:\n\n${block(about.stack.split('\n').slice(0, 25).join('\n'))}`, `Versions:\n\n${block(seen)}`, devices && `Devices, the newest first:\n\n${block(devices)}`,
    words.length ? `What the last players wrote:\n\n${words.map(block).join('\n\n')}` : null,
  ].filter(Boolean).join('\n\n')
  const more = newest && `From the newest report with details (${day(newest.made)}):\n\n${block(`${device(newest)}\n${newest.release}, PortHub ${newest.app}`)}\n\n`
  return [body, more && more + details(newest, ISSUE_MAX - body.length - more.length), FINISH].filter(Boolean).join('\n\n')
}

/** [body] with our part replaced. Null when a maintainer took the marks out: then the text is theirs. */
export function updated(body, fresh) {
  const from = body.indexOf(START); const to = body.indexOf(FINISH)
  if (from < 0 || to < from) return null
  return body.slice(0, from) + fresh.slice(fresh.indexOf(START), fresh.indexOf(FINISH)) + body.slice(to)
}
