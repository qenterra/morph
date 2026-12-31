// Exercise the exact non-mutating Installer JS source with controlled volumes.
// Real PackageKit behavior is checked separately using read-only choices.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const distribution = fs.readFileSync(path.join(__dirname, '../../packaging/instrument/distribution.xml'), 'utf8');
const script = distribution.match(/<script>\s*<!\[CDATA\[([\s\S]*?)\]\]>\s*<\/script>/)[1];
const id = 'com.qenterra.morph.instrument';
const root = '/Volumes/Test/Library/Audio/Plug-Ins/';
const simulate = (files, mountpoint = '/Volumes/Test') => {
    const result = {};
    const properties = new Map(Object.entries(files));
    const sandbox = {my: {target: {mountpoint}, result}, system: {files: {
        fileExistsAtPath: file => properties.has(file),
        plistAtPath: file => properties.get(file.replace('/Contents/Info.plist', ''))
    }}};
    return {allowed: vm.runInNewContext(`${script}\ncheckPreviousPreview()`, sandbox), result};
};
assert.equal(simulate({}).allowed, true);
assert.equal(simulate({[root + 'VST3/Morph.vst3']: {CFBundleIdentifier: 'com.qenterra.morph'}}).allowed, true);
assert.equal(simulate({[root + 'Components/Morph.component']: {CFBundleIdentifier: 'com.qenterra.morph'}}).allowed, true);
for (const suffix of ['VST3/Morph Instrument.vst3','Components/Morph Instrument.component']) {
    const previous = simulate({[root + suffix]: {CFBundleIdentifier: id}});
    assert.equal(previous.allowed, false);
    assert.equal(previous.result.type, 'Fatal');
    assert.ok(previous.result.message.includes(root + suffix));
    const unknown = simulate({[root + suffix]: null});
    assert.equal(unknown.allowed, false);
    assert.ok(unknown.result.message.includes('could not be recognized'));
}
for (const suffix of ['VST3/Morph 1.1.vst3','Components/Morph 1.1.component']) {
    assert.equal(simulate({[root + suffix]: {CFBundleIdentifier: id}}).allowed, true);
    const unknown = simulate({[root + suffix]: {CFBundleIdentifier: 'com.other.plugin'}});
    assert.equal(unknown.allowed, false);
    assert.ok(unknown.result.message.includes(root + suffix));
}
assert.equal(simulate({'/Library/Audio/Plug-Ins/VST3/Morph Instrument.vst3': {CFBundleIdentifier: id}}, '/').allowed, false);
console.log('Installer guard: clean volumes, legacy coexistence, previous-preview conflict, valid upgrade and unknown occupant all passed.');
