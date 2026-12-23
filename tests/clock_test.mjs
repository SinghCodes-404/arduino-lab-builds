// Runs the compiled Uno program in a simulator (avr8js), connected to a
// simulated DS3231 clock module and a simulated 16x2 LCD.
import { readFileSync } from 'node:fs';
import assert from 'node:assert/strict';
import avr from 'avr8js';
const { CPU, avrInstruction, AVRTimer, timer0Config, AVRUSART, usart0Config, AVRTWI, twiConfig } = avr;

const HZ = 16e6;
const bcd = (n) => ((n / 10) << 4) | n % 10;
const unbcd = (b) => (b >> 4) * 10 + (b & 15);

function loadHex(path) {
  const flash = new Uint8Array(0x8000);
  for (const line of readFileSync(path, 'utf8').split('\n')) {
    if (line.slice(7, 9) !== '00') continue;
    const size = parseInt(line.slice(1, 3), 16), at = parseInt(line.slice(3, 7), 16);
    for (let i = 0; i < size; i++) flash[at + i] = parseInt(line.substr(9 + i * 2, 2), 16);
  }
  return new Uint16Array(flash.buffer);
}

class Clock {
  constructor(cpu, start, lostPower) {
    Object.assign(this, { cpu, base: Date.parse(start + 'Z'), from: 0, pointer: 0, first: true });
    this.status = lostPower ? 0x80 : 0;
    this.temperature = [24, 0x40];  // 24.25 C
  }
  date() { return new Date(this.base + Math.floor((this.cpu.cycles - this.from) / HZ) * 1000); }
  begin() { this.first = true; this.incoming = []; }
  write(b) {
    if (this.first) { this.pointer = b; this.first = false; return; }
    if (this.pointer === 0x0f) this.status = b;
    if (this.pointer < 7) this.incoming[this.pointer] = b;
    if (this.pointer++ === 6) {
      const [s, m, h, , d, mo, y] = this.incoming;
      this.base = Date.UTC(2000 + unbcd(y), unbcd(mo & 0x7f) - 1, unbcd(d), unbcd(h), unbcd(m), unbcd(s));
      this.from = this.cpu.cycles;
    }
  }
  read() {
    const d = this.date();
    const regs = { 0: bcd(d.getUTCSeconds()), 1: bcd(d.getUTCMinutes()), 2: bcd(d.getUTCHours()),
      3: d.getUTCDay() || 7, 4: bcd(d.getUTCDate()), 5: bcd(d.getUTCMonth() + 1), 6: bcd(d.getUTCFullYear() % 100),
      0x0f: this.status, 0x11: this.temperature[0], 0x12: this.temperature[1] };
    return regs[this.pointer++] ?? 0;
  }
}

class Lcd {
  ram = new Array(128).fill(' '); at = 0; last = 0; fourBit = false; high = null;
  begin() {}
  write(b) {  // P0 = RS, P2 = E, P4-P7 = data; the LCD reads when E falls
    if ((this.last & 4) && !(b & 4)) this.nibble(this.last >> 4, this.last & 1);
    this.last = b;
  }
  nibble(n, rs) {
    if (!this.fourBit) { if (n === 2) this.fourBit = true; return; }
    if (this.high === null) { this.high = n; return; }
    const byte = (this.high << 4) | n;
    this.high = null;
    if (rs) this.ram[this.at++ & 127] = String.fromCharCode(byte);
    else if (byte & 0x80) this.at = byte & 0x7f;
    else if (byte === 1) { this.ram.fill(' '); this.at = 0; }
  }
  lines() { return [0, 0x40].map((a) => this.ram.slice(a, a + 16).join('')); }
}

function boot(hex, { start = '2026-12-23T09:30:00', lostPower = false, clockPresent = true } = {}) {
  const cpu = new CPU(loadHex(hex));
  new AVRTimer(cpu, timer0Config);
  const uart = new AVRUSART(cpu, usart0Config, HZ);
  const twi = new AVRTWI(cpu, twiConfig, HZ);
  const board = { clock: new Clock(cpu, start, lostPower), lcd: new Lcd(), serial: '' };
  uart.onByteTransmit = (b) => { board.serial += String.fromCharCode(b); };
  let device = null;
  twi.eventHandler = {
    start: () => twi.completeStart(),
    stop: () => { device = null; twi.completeStop(); },
    connectToSlave: (address, write) => {
      device = address === 0x27 ? board.lcd : address === 0x68 && clockPresent ? board.clock : null;
      if (device && write) device.begin();
      twi.completeConnect(!!device);
    },
    writeByte: (b) => { device?.write(b); twi.completeWrite(!!device); },
    readByte: () => twi.completeRead(device?.read?.() ?? 0xff),
  };
  board.run = (seconds) => {
    const end = cpu.cycles + seconds * HZ;
    while (cpu.cycles < end) { avrInstruction(cpu); cpu.tick(); }
  };
  board.send = (text) => { for (const c of text) { uart.writeByte(c.charCodeAt(0)); board.run(0.002); } board.run(0.3); };
  return board;
}

const hex = process.argv[2];
const tests = {
  'shows time, temperature and date, and ticks'() {
    const b = boot(hex); b.run(2.5);
    const [top, bottom] = b.lcd.lines();
    assert.match(top, /^ 9:30:0[12] AM  24C$/);
    assert.equal(bottom, 'Wed 23 Dec 2026 ');
    b.run(1); assert.notEqual(b.lcd.lines()[0], top);
  },
  'rolls over midnight, new year and 12 AM'() {
    const b = boot(hex, { start: '2026-12-31T23:59:58' }); b.run(3);
    const [top, bottom] = b.lcd.lines();
    assert.match(top, /^12:00:0\d AM/); assert.equal(bottom, 'Fri 01 Jan 2027 ');
  },
  'noon is 12 PM'() {
    const b = boot(hex, { start: '2028-02-29T12:00:00' }); b.run(1.6);
    assert.match(b.lcd.lines()[0], /^12:00:0\d PM/); assert.equal(b.lcd.lines()[1], 'Tue 29 Feb 2028 ');
  },
  'asks for the time after a flat coin cell, then accepts it'() {
    const b = boot(hex, { lostPower: true }); b.run(1.5);
    assert.equal(b.lcd.lines()[0].trim(), 'Time not set');
    b.send('2026-12-24 18:05:00\r\n');
    assert.match(b.serial, /Clock set/); assert.match(b.lcd.lines()[0], /^ 6:05:0\d PM/);
    assert.equal(b.clock.status & 0x80, 0);
  },
  'rejects bad input and keeps the time'() {
    const b = boot(hex); b.run(1.5);
    for (const bad of ['2026-02-30 10:00:00', '2026-12-24 25:00:00', 'hello', '2026-12-24 18:05:00 and much more text'])
      { b.serial = ''; b.send(bad + '\n'); assert.match(b.serial, /Use: YYYY/, bad); }
    assert.match(b.lcd.lines()[0], /^ 9:30/);
  },
  'says when the clock module is missing'() {
    const b = boot(hex, { clockPresent: false }); b.run(1.5);
    assert.deepEqual(b.lcd.lines().map((l) => l.trim()), ['Clock module', 'not found']);
  },
};
for (const [name, test] of Object.entries(tests)) { test(); console.log('ok  ' + name); }
