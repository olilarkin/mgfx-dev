// Posts the mean square of each ear over blocks of 16 quanta.
class Meter extends AudioWorkletProcessor {
    constructor() {
        super();
        this.sums = [0, 0];
        this.quanta = 0;
    }
    process(inputs) {
        inputs[0].forEach((channel, i) => {
            for (let j = 0; j < channel.length; j++) this.sums[i] += channel[j] * channel[j];
        });
        if (++this.quanta === 16) {
            this.port.postMessage(this.sums.map(sum => sum / (16 * 128)));
            this.sums = [0, 0];
            this.quanta = 0;
        }
        return true;
    }
}
registerProcessor('meter', Meter);
