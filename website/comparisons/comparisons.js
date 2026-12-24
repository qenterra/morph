import {mountComparisons} from './comparison-player.js';
import {comparisonStreams} from './comparison-streams.js';
import {comparisonWaveforms} from './comparison-waveforms.js';

const host = document.getElementById('morph-comparisons');
const groups = comparisonStreams.map(group => ({
  ...group,
  samples: group.samples.map(sample => ({...sample,peaks:comparisonWaveforms[sample.key]})),
}));
if (host) mountComparisons(host, groups);
