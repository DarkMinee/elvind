// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The registry admits new sync chains. Decision (David, 2026-12-18): when the
// free plan is not enough, close new sign-ups; existing chains keep working.
// Sign-ups are refused when any of these holds:
//  - an administrator closed them by hand (until reopened by hand);
//  - today's usage passed CLOSE_SIGNUPS_AT of the daily free requests
//    (reported by the hourly check; reopens by itself the next UTC day);
//  - there are already MAX_CHAINS chains;
//  - MAX_NEW_CHAINS_PER_DAY chains were already created today.

import type { Sql } from "./sync.ts";

export interface RegistryConfig {
  maxChains: number;
  maxNewChainsPerDay: number;
  dailyRequestLimit: number;
  closeSignupsAt: number; // share of dailyRequestLimit, 0..1
}

export interface RegistryStatus {
  chains: number;
  newToday: number;
  day: string;
  manualClosed: boolean;
  usageToday: number | null;
  usageCheckedAt: number | null;
  signupsOpen: boolean;
  reason: string | null;
  // Today's usage passed CLOSE_SIGNUPS_AT: the browser shows a discreet
  // "servers are busy" notice on the Sync settings page.
  busy: boolean;
}

export const utcDay = (t: number): string => new Date(t).toISOString().slice(0, 10);

export class Registry {
  constructor(private readonly sql: Sql, private readonly cfg: RegistryConfig) {
    sql.exec(`CREATE TABLE IF NOT EXISTS registry (
      id INTEGER PRIMARY KEY CHECK (id = 1),
      chains INTEGER NOT NULL DEFAULT 0,
      day TEXT NOT NULL DEFAULT '',
      new_today INTEGER NOT NULL DEFAULT 0,
      manual_closed INTEGER NOT NULL DEFAULT 0,
      usage_day TEXT,
      usage_today INTEGER,
      usage_checked_at INTEGER
    )`);
    sql.exec(`INSERT OR IGNORE INTO registry (id) VALUES (1)`);
  }

  private row(now: number) {
    const r = this.sql.exec(`SELECT * FROM registry WHERE id = 1`).toArray()[0];
    const day = utcDay(now);
    const sameDay = r.day === day;
    const usageToday = r.usage_day === day && r.usage_today !== null ? Number(r.usage_today) : null;
    return {
      chains: Number(r.chains),
      newToday: sameDay ? Number(r.new_today) : 0,
      day,
      manualClosed: Number(r.manual_closed) !== 0,
      usageToday,
      usageCheckedAt: r.usage_checked_at === null ? null : Number(r.usage_checked_at),
    };
  }

  status(now = Date.now()): RegistryStatus {
    const r = this.row(now);
    const busy = r.usageToday !== null && r.usageToday >= this.cfg.dailyRequestLimit * this.cfg.closeSignupsAt;
    let reason: string | null = null;
    if (r.manualClosed) reason = "closed by the administrator";
    else if (busy)
      reason = "today's usage is close to the free plan limit";
    else if (r.chains >= this.cfg.maxChains) reason = "the maximum number of sync chains is reached";
    else if (r.newToday >= this.cfg.maxNewChainsPerDay) reason = "too many new sync chains today";
    return { ...r, signupsOpen: reason === null, reason, busy };
  }

  admit(now = Date.now()): { ok: boolean; reason: string | null } {
    const s = this.status(now);
    if (!s.signupsOpen) return { ok: false, reason: s.reason };
    this.sql.exec(`UPDATE registry SET chains = ?, day = ?, new_today = ? WHERE id = 1`,
      s.chains + 1, s.day, s.newToday + 1);
    return { ok: true, reason: null };
  }

  release(): void {
    this.sql.exec(`UPDATE registry SET chains = MAX(chains - 1, 0) WHERE id = 1`);
  }

  setManualClosed(closed: boolean): void {
    this.sql.exec(`UPDATE registry SET manual_closed = ? WHERE id = 1`, closed ? 1 : 0);
  }

  reportUsage(requestsToday: number, now = Date.now()): void {
    this.sql.exec(`UPDATE registry SET usage_day = ?, usage_today = ?, usage_checked_at = ? WHERE id = 1`,
      utcDay(now), requestsToday, now);
  }
}
