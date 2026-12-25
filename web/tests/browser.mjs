// Finds Chrome or Edge for web/tests/ when --browser and PURR_BROWSER aren't given
// (mirrors cmake/WebTest.cmake's find_program(PURR_BROWSER ...)).
import { existsSync, statSync } from 'node:fs';
import { delimiter, join } from 'node:path';
import { start } from '../../tools/test_program.mjs';

function isFile(path) {
    try {
        return existsSync(path) && statSync(path).isFile();
    } catch {
        return false;
    }
}

export function resolveBrowser(cliBrowser = '') {
    if (cliBrowser) return cliBrowser;
    for (const envVar of [process.env.PURR_BROWSER, process.env.CHROME_BIN]) {
        if (envVar && isFile(envVar)) return envVar;
    }
    const names = process.platform === 'win32'
        ? ['chrome.exe', 'msedge.exe']
        : ['google-chrome', 'google-chrome-stable', 'chromium', 'chromium-browser', 'chrome', 'msedge'];
    for (const dir of (process.env.PATH || '').split(delimiter).filter(Boolean)) {
        for (const name of names) {
            const candidate = join(dir, name);
            if (isFile(candidate)) return candidate;
        }
    }
    const standard = process.platform === 'win32'
        ? [
            'C:/Program Files/Google/Chrome/Application/chrome.exe',
            'C:/Program Files (x86)/Google/Chrome/Application/chrome.exe',
            'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe',
            'C:/Program Files/Microsoft/Edge/Application/msedge.exe',
        ]
        : process.platform === 'darwin'
        ? [
            '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome',
            '/Applications/Microsoft Edge.app/Contents/MacOS/Microsoft Edge',
        ]
        : [
            '/usr/bin/google-chrome',
            '/usr/bin/google-chrome-stable',
            '/usr/bin/chromium',
            '/usr/bin/chromium-browser',
        ];
    for (const candidate of standard) {
        if (isFile(candidate)) return candidate;
    }
    return '';
}

/**
 * `url` in headless `browser`, with a profile of its own in the folder `profile`. Ended with the test, or by `stop()`, which
 * is over once every process of it has gone: Windows keeps a browser's files until then.
 */
export const showPage = (browser, profile, url, flags = []) => start(browser, ['--headless', '--mute-audio', '--no-first-run',
    '--no-default-browser-check', '--disable-extensions', ...flags, `--user-data-dir=${profile}`, url], { what: 'the browser', seconds: 1800 });
