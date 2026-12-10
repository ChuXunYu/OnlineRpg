#!/usr/bin/env node
'use strict';

const fs = require('fs');
const vm = require('vm');

function checkStaticBindings() {
  const html = fs.readFileSync('web/index.html', 'utf8');
  const js = fs.readFileSync('web/app.js', 'utf8');

  // 1. Verify JS syntax
  new vm.Script(js, { filename: 'web/app.js' });

  // 2. Verify all referenced DOM IDs exist in web/index.html
  const htmlIds = new Set([...html.matchAll(/id="([^"]+)"/g)].map((m) => m[1]));
  const jsIdRefs = new Set([
    ...[...js.matchAll(/getElementById\(\s*['"]([^'"]+)['"]\s*\)/g)].map((m) => m[1]),
    ...[...js.matchAll(/\$\(\s*['"]#?([^'"\s.#\[\]]+)['"]\s*\)/g)].map((m) => m[1]),
  ]);

  const missing = [...jsIdRefs].filter((id) => !htmlIds.has(id));
  if (missing.length > 0) {
    console.error('Missing DOM IDs in web/index.html:', missing);
    process.exit(1);
  }
  console.log(`[PASS] JS syntax OK & all ${jsIdRefs.size} DOM ID bindings verified against web/index.html`);
}

async function runPlaywrightE2E() {
  const { chromium } = require('playwright');
  const url = process.env.RPG_WEB_URL || 'http://127.0.0.1:18080/';

  const browser = await chromium.launch();
  const page = await browser.newPage();
  const pageErrors = [];
  const consoleErrors = [];
  page.on('pageerror', (e) => pageErrors.push(e.message));
  page.on('console', (m) => {
    if (m.type() === 'error') consoleErrors.push(m.text());
  });

  try {
    await page.goto(url, { waitUntil: 'networkidle' });
    await page.waitForSelector('#ws-status-text');

    // Register (auto-logs in and opens #lobby-view.active)
    await page.locator('.auth-tab').nth(1).click();
    await page.fill('#reg-username', 'ci_hero');
    await page.fill('#reg-password', 'CiPass123!');
    await page.locator('#register-form button[type="submit"]').click();
    await page.waitForSelector('#lobby-view.active', { timeout: 15000 });

    // Send chat and verify live render
    await page.fill('#chat-input', 'Hello from Playwright CI!');
    await page.locator('#chat-form button[type="submit"]').click();
    await page.waitForFunction(
      () => document.querySelector('#chat-messages').innerText.includes('Hello from Playwright CI!'),
      { timeout: 10000 }
    );

    // Start PvE dungeon & cast a skill
    await page.locator('#dungeon-grid button').first().click();
    await page.waitForSelector('#battle-view.active', { timeout: 10000 });
    await page.locator('#skill-buttons button[data-skill-idx]:not(:disabled)').first().click();
    await page.waitForTimeout(400);
  } finally {
    await browser.close();
  }

  if (pageErrors.length > 0 || consoleErrors.length > 0) {
    console.error('Page errors:', pageErrors);
    console.error('Console errors:', consoleErrors);
    process.exit(1);
  }
  console.log('[PASS] Playwright Real Chromium E2E PASSED with 0 page/console errors!');
}

if (process.argv.includes('--check-only')) {
  checkStaticBindings();
} else {
  checkStaticBindings();
  runPlaywrightE2E().catch((err) => {
    console.error(err);
    process.exit(1);
  });
}
