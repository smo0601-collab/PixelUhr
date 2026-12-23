// Reads calendar files (.ics, RFC 5545) for the event import. Pure functions
// without access to the page; covered by tests/ui.test.cjs.

// Content lines may be folded; a continuation starts with a space or tab.
function icsLines(text) {
  return String(text).replace(/^\uFEFF/, "").replace(/\r\n?/g, "\n").replace(/\n[ \t]/g, "").split("\n");
}

function icsText(value) {
  return value.replace(/\\n/gi, " ").replace(/\\([,;\\])/g, "$1").replace(/\s+/g, " ").trim();
}

// Returns { date: "YYYY-MM-DD", time: "HH:MM" or "" } in the browser's time zone.
function icsDate(value) {
  const match = /^(\d{4})(\d{2})(\d{2})(?:T(\d{2})(\d{2})(\d{2})?(Z)?)?/.exec(value);
  if (!match) return null;
  const pad = (number) => String(number).padStart(2, "0");
  if (match[7]) {
    const local = new Date(Date.UTC(+match[1], match[2] - 1, +match[3], +match[4], +match[5]));
    return {
      date: `${local.getFullYear()}-${pad(local.getMonth() + 1)}-${pad(local.getDate())}`,
      time: `${pad(local.getHours())}:${pad(local.getMinutes())}`
    };
  }
  return { date: `${match[1]}-${match[2]}-${match[3]}`, time: match[4] ? `${match[4]}:${match[5]}` : "" };
}

function parseIcs(text) {
  const events = [];
  let current = null;
  let depth = 0;
  for (const line of icsLines(text)) {
    const colon = line.search(/:(?=(?:[^"]*"[^"]*")*[^"]*$)/);
    if (colon < 0) continue;
    const name = line.slice(0, colon).split(";")[0].toUpperCase();
    const value = line.slice(colon + 1);
    if (name === "BEGIN") {
      if (value.trim().toUpperCase() === "VEVENT") { current = { name: "", exceptions: [] }; depth = 0; }
      else if (current) depth++;  // VALARM and other parts of an event
      continue;
    }
    if (name === "END") {
      if (current && depth > 0) depth--;
      else if (current) {
        if (current.date && current.name && !current.cancelled) events.push(current);
        current = null;
      }
      continue;
    }
    if (!current || depth > 0) continue;
    if (name === "SUMMARY") current.name = icsText(value).slice(0, 60);
    else if (name === "DTSTART") Object.assign(current, icsDate(value) || {});
    else if (name === "RRULE") current.rule = Object.fromEntries(value.split(";").map((part) => part.toUpperCase().split("=")));
    else if (name === "EXDATE") for (const part of value.split(",")) current.exceptions.push(icsDate(part)?.date);
    else if (name === "STATUS") current.cancelled = value.trim().toUpperCase() === "CANCELLED";
  }
  return events;
}

function icsAddDays(date, days) {
  const [y, m, d] = date.split("-").map(Number);
  return new Date(Date.UTC(y, m - 1, d + days)).toISOString().slice(0, 10);
}

// Dates of a limited series (COUNT, UNTIL or exceptions) up to `until`.
function icsExpand(event, frequency, interval, until) {
  const rule = event.rule;
  const last = rule.UNTIL ? icsDate(rule.UNTIL)?.date || until : until;
  const count = Number(rule.COUNT) || Infinity;
  const [y, m, d] = event.date.split("-").map(Number);
  const dates = [];
  for (let step = 0, seen = 0; step < 4000 && seen < count; step++) {
    let date;
    if (frequency === "DAILY") date = icsAddDays(event.date, step * interval);
    else if (frequency === "WEEKLY") date = icsAddDays(event.date, step * interval * 7);
    else {
      const months = (frequency === "MONTHLY" ? 1 : 12) * interval * step;
      const value = new Date(Date.UTC(y, m - 1 + months, d));
      date = value.toISOString().slice(0, 10);
      if (value.getUTCDate() !== d) {  // e.g. the 31st in a short month
        if (date > last) break;
        continue;
      }
    }
    if (date > last || date > until) break;
    seen++;
    if (!event.exceptions.includes(date)) dates.push(date);
  }
  return dates;
}

// Turns calendar entries into clock events from `today` on. Simple endless
// series become one repeating event, everything else single dates within a year.
function icsToEvents(entries, today) {
  const horizon = icsAddDays(today, 366);
  const repeats = { WEEKLY: 3, MONTHLY: 2, YEARLY: 1 };
  const result = [];
  const known = new Set();
  const add = (event) => {
    const key = [event.name, event.date, event.time, event.repeat].join("|");
    if (known.has(key)) return;
    known.add(key);
    result.push(event);
  };
  let unsupported = 0;
  for (const entry of entries) {
    const single = { name: entry.name, time: entry.time, repeat: 0, interval: 1 };
    if (!entry.rule) {
      if (entry.date >= today) add({ ...single, date: entry.date });
      continue;
    }
    const frequency = entry.rule.FREQ;
    const interval = Math.max(1, Number(entry.rule.INTERVAL) || 1);
    const [y, m, d] = entry.date.split("-").map(Number);
    const weekday = ["SU", "MO", "TU", "WE", "TH", "FR", "SA"][new Date(Date.UTC(y, m - 1, d)).getUTCDay()];
    // Only rules that repeat the start date itself, not "second Tuesday".
    const plain = (!entry.rule.BYDAY || (frequency === "WEEKLY" && entry.rule.BYDAY === weekday)) &&
      (!entry.rule.BYMONTHDAY || Number(entry.rule.BYMONTHDAY) === d) &&
      (!entry.rule.BYMONTH || Number(entry.rule.BYMONTH) === m) && !entry.rule.BYSETPOS;
    if (!plain || !["DAILY", "WEEKLY", "MONTHLY", "YEARLY"].includes(frequency)) {
      unsupported++;
      if (entry.date >= today) add({ ...single, date: entry.date });
      continue;
    }
    const endless = !entry.rule.COUNT && !entry.rule.UNTIL && !entry.exceptions.length;
    if (endless && repeats[frequency] && interval <= (frequency === "YEARLY" ? 1 : 12)) {
      add({ ...single, date: entry.date, repeat: repeats[frequency], interval });
      continue;
    }
    for (const date of icsExpand(entry, frequency, interval, horizon)) if (date >= today) add({ ...single, date });
  }
  result.sort((a, b) => (a.repeat ? "0" : a.date).localeCompare(b.repeat ? "0" : b.date));
  return { events: result, unsupported };
}
