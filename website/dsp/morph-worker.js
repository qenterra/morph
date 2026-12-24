// MIT · QenTerra. A dedicated worker can be terminated even inside an FFT or alignment pass.
import { processPair } from './morph-core.js';

self.onmessage = ({ data }) => {
    try {
        const output=processPair(data.a,data.b,data.amount,data.timing,progress=>self.postMessage({ progress }));
        self.postMessage({ output }, [...output.ab,...output.ba].map(c=>c.buffer));
    } catch (error) {
        self.postMessage({ error:error.message || 'The files could not be processed.' });
    }
};
