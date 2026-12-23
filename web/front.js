// The front: two pictures, and everything that moves drawn over them. The pictures are rendered by skin/panel.py and
// skin/deck_web.py; all places here are in their units, 900 across and 600 down.
import * as dots from './dots.js';

const white = [255, 255, 255], dim = [155, 155, 156], black = [6, 6, 7], green = [146, 255, 196];
const deckTop = 474;

const knobs = [
    { name: 'Autotune', x: 112, low: 0, high: 100 },
    { name: 'Voice Changer', x: 281, low: -10, high: 10 },
    { name: 'Robot', x: 450, low: 0, high: 100 },
    { name: 'Reverb', x: 619, low: 0, high: 100 },
    { name: 'Glitch', x: 788, low: 0, high: 100 },
];
const knobY = 317, knobRadius = 51;
export const keys = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
export const scales = ['Chromatic', 'Major', 'Minor', 'Harmonic Minor', 'Major Pentatonic', 'Minor Pentatonic', 'Blues', 'Dorian', 'Mixolydian'];

const limit = (low, high, x) => Math.min (high, Math.max (low, x));
const inside = ([x, y, w, h], by) => [x + by, y + by, w - 2 * by, h - 2 * by];

/** Puts an element over the pictures. */
function place (element, [x, y, w, h])
{
    Object.assign (element.style, { left: `${x / 9}%`, top: `${y / 6}%`, width: `${w / 9}%`, height: `${h / 6}%` });
    return element;
}

function make (kind, attributes = {})
{
    const element = document.createElement (kind);
    for (const [name, value] of Object.entries (attributes)) element.setAttribute (name, value);
    return element;
}

/** After a click with the mouse the button does not keep the keyboard: the space bar is for PLAY. */
const letGo = (element, e) => { if (e.detail > 0) element.blur(); };

/** Light from the window falling across the glass of a display, and the shadow of the pocket at its top. */
function sheen (g, [x, y, w, h], scale)
{
    const lean = 0.7 * h, light = g.createLinearGradient (x, y, x + 0.4 * w, y + h);
    light.addColorStop (0, 'rgb(255 255 255 / 0.075)');
    light.addColorStop (1, 'rgb(255 255 255 / 0.012)');
    g.fillStyle = light;
    g.beginPath();
    g.moveTo (x, y);
    g.lineTo (x + 0.46 * w + lean, y);
    g.lineTo (x + 0.46 * w, y + h);
    g.lineTo (x, y + h);
    g.fill();

    const shade = g.createLinearGradient (0, y, 0, y + 7 * scale);
    shade.addColorStop (0, 'rgb(0 0 0 / 0.55)');
    shade.addColorStop (1, 'rgb(0 0 0 / 0)');
    g.fillStyle = shade;
    g.fillRect (x, y, w, 7 * scale);
}

//======================================================================================================================
/** Everything that is drawn on the glass: knows its place and draws itself again when told. */
class Drawn
{
    constructor (front, area) { this.front = front; this.area = area; front.drawn.push (this); }

    repaint()
    {
        const { glass: g, scale } = this.front;
        if (scale === 0) return;
        const area = this.front.pixels (this.area);
        g.save();
        g.beginPath();
        g.rect (...area);
        g.clip();
        g.clearRect (...area);
        this.paint (g, area, scale);
        g.restore();
    }
}

class Knob extends Drawn
{
    constructor (front, k, value, onChange)
    {
        const { x, name, low, high } = knobs[k];
        super (front, [x - 28, knobY + 73 - 12.5, 56, 25]);
        Object.assign (this, { x, low, high, value, onChange, hot: false });

        const element = this.element = place (make ('div', { class: 'knob', role: 'slider', tabindex: 0, 'aria-label': name, 'aria-valuemin': low, 'aria-valuemax': high }), [x - 57, knobY - 57, 114, 143]);
        front.device.append (element);
        front.tips.add (element, () => 'Drag up or down, or use the mouse wheel. Shift: fine steps. Double-click: 0');

        let from = null;
        element.addEventListener ('pointerdown', e =>
        {
            if (e.button !== 0) return;
            element.setPointerCapture (e.pointerId);
            from = { y: e.clientY, value: this.value };
            front.tips.hide();
        });
        element.addEventListener ('pointermove', e =>
        {
            if (from === null) return;
            from.value = limit (low, high, from.value + (from.y - e.clientY) * (high - low) / 230 * (e.shiftKey ? 0.2 : 1));
            from.y = e.clientY;
            this.set (e.shiftKey ? from.value : Math.round (from.value));
        });
        for (const end of ['pointerup', 'pointercancel']) element.addEventListener (end, () => { from = null; });
        element.addEventListener ('dblclick', () => this.set (0));
        element.addEventListener ('wheel', e =>
        {
            e.preventDefault();
            const step = e.shiftKey ? 0.1 : high - low > 50 ? 2 : 1, turn = e.deltaY || e.deltaX;      // shift turns some wheels sideways
            if (turn !== 0) this.set (this.value + (turn < 0 ? step : -step));
        }, { passive: false });
        element.addEventListener ('keydown', e =>
        {
            const step = e.shiftKey ? 0.1 : 1, to = { ArrowUp: this.value + step, ArrowRight: this.value + step, ArrowDown: this.value - step, ArrowLeft: this.value - step,
                                                      PageUp: this.value + 10 * step, PageDown: this.value - 10 * step, Home: low, End: high }[e.key];
            if (to === undefined) return;
            e.preventDefault();
            this.set (to);
        });
        for (const [event, hot] of [['pointerenter', true], ['pointerleave', false]]) element.addEventListener (event, () => { this.hot = hot; this.repaint(); });
        this.set (value, true);
    }

    get text()
    {
        const text = Number.isInteger (this.value) ? String (this.value) : this.value.toFixed (1);
        return this.low < 0 && this.value > 0 ? `+${text}` : text;
    }

    set (value, quietly = false)
    {
        const next = Math.round (10 * limit (this.low, this.high, value)) / 10;
        if (next === this.value && ! quietly) return;
        this.value = next;
        this.element.setAttribute ('aria-valuenow', next);
        this.element.setAttribute ('aria-valuetext', this.text);
        this.repaint();
        if (! quietly) this.onChange (next);
    }

    repaint()
    {
        super.repaint();

        // The pointer: a slot milled into the cap and filled with black. Light comes from the upper left, so the lower right
        // wall of the slot catches it. The camera sees the outer knobs a little from the side.
        const { glass: g, scale } = this.front;
        if (scale === 0) return;
        const cx = this.x + 0.0094 * (this.x - 450), cy = knobY + 0.0094 * (knobY - 237);
        const angle = (-135 + 270 * (this.value - this.low) / (this.high - this.low)) * Math.PI / 180;
        g.save();
        g.scale (scale, scale);
        g.clearRect (cx - 40, cy - 40, 80, 80);
        g.lineCap = 'round';
        for (const [colour, width, shift] of [['rgb(255 255 255 / 0.8)', 5.6, 0.65], ['rgb(0 0 0 / 0.35)', 5.8, -0.45], ['#060607', 5, 0], ['#1d1d1f', 2.6, 0.45]])
        {
            g.strokeStyle = colour;
            g.lineWidth = width;
            g.beginPath();
            g.moveTo (cx + 14 * Math.sin (angle) + shift, cy - 14 * Math.cos (angle) + shift);
            g.lineTo (cx + 31.5 * Math.sin (angle) + shift, cy - 31.5 * Math.cos (angle) + shift);
            g.stroke();
        }
        g.restore();
    }

    paint (g, area, scale)
    {
        sheen (g, area, scale);
        dots.draw (g, this.text, area, 0, dots.whole (dots.large, scale), white, this.hot ? 2 : 1);
    }
}

//======================================================================================================================
/** A spectrum analyzer as in a hi-fi rack: fifteen bars of white segments, and the frequencies in green below them. */
class Analyzer extends Drawn
{
    static bars = 15;
    static rows = 13;
    static softest = -62;                                               // dB
    static perRow = 4;
    static labels = ['', '57', '', '134', '', '400', '', '1K', '', '2K2', '', '6K3', '', '16K', ''];

    constructor (front, area, name)
    {
        super (front, inside (area, 3));
        this.name = name;
        this.level = new Array (Analyzer.bars).fill (Analyzer.softest);
        this.lit = new Array (Analyzer.bars).fill (0);
        front.device.append (place (make ('div', { role: 'img', 'aria-label': `Spectrum of the ${name.toLowerCase()}` }), area));
    }

    /** @param measured  15 levels in dB, or nothing when there is no sound */
    advance (measured, seconds)
    {
        const { bars, rows, softest, perRow } = Analyzer;
        for (let b = 0; b < bars; ++b)
        {
            // Up at once, down at a steady pace: from top to bottom in half a second
            const heard = measured !== null && measured[b] < 0 ? Math.max (softest, measured[b]) : measured !== null && measured[b] >= 0 ? 0 : softest;
            this.level[b] = Math.max (this.level[b] - seconds * rows * perRow / 0.5, heard);
            const now = limit (0, rows, Math.floor ((this.level[b] - softest) / perRow));
            if (now === this.lit[b]) continue;
            this.lit[b] = now;
            if (this.dark !== undefined) this.paintBar (this.front.glass, b);
        }
    }

    segments (b, from, to)                                              { return [this.left + b * this.column, this.bottom - to * this.row, this.bar, (to - from) * this.row]; }

    /** Two pictures, everything dark and everything lit: the bars are cut out of the second one. */
    prepare ([, , width, height], scale)
    {
        const { bars, rows, labels } = Analyzer, size = dots.whole (dots.small, scale), writing = 7 * size, space = Math.round (3 * scale);
        this.column = Math.floor ((width - space) / bars);
        this.bar = Math.round (0.85 * this.column);
        this.left = Math.floor ((width - bars * this.column + this.column - this.bar) / 2);
        this.row = Math.floor ((height - writing - 4 * space) / rows);
        const segment = Math.max (2, Math.round (0.7 * this.row)), spare = height - writing - rows * this.row, gap = Math.round (0.38 * spare);
        this.bottom = height - writing - gap - Math.floor ((spare - gap) / 2);

        [this.dark, this.bright] = [0, 1].map (() => Object.assign (document.createElement ('canvas'), { width, height }));
        const off = this.dark.getContext ('2d'), on = this.bright.getContext ('2d');
        sheen (off, [0, 0, width, height], scale);

        // The name covers the tops of the lowest notes, which no voice reaches
        const top = this.bottom - rows * this.row + this.row - segment, covered = this.left + dots.widthOf (this.name.length, size) + space, under = top + writing + (space >> 1);
        const dot = Math.max (2, Math.round (1.6 * scale)), speck = (dot + 1) >> 1;
        for (let b = 0; b < bars; ++b)
        {
            for (let r = 0; r < rows; ++r)
            {
                const [x, cellTop, w] = this.segments (b, r, r + 1), y = cellTop + this.row - segment;
                if (x < covered && y < under) continue;

                // Unlit, two lines of specks can just be made out
                off.fillStyle = '#63656f';
                for (const line of [y + (segment >> 2), y + (3 * segment >> 2)])
                    for (let at = x + ((dot - speck) >> 1); at + speck <= x + w; at += dot) off.fillRect (at, Math.min (line, y + segment - 1), speck, Math.max (1, segment >> 2));

                // Lit, they nearly melt together, and shine a little on the glass around them
                on.fillStyle = 'rgb(255 255 255 / 0.13)';
                on.fillRect (x, cellTop, w, this.row);
                on.fillStyle = '#fff';
                on.fillRect (x, y, w, segment);
                on.fillStyle = 'rgb(44 51 80 / 0.2)';
                for (let at = x + dot - 1; at < x + w - 1; at += dot) on.fillRect (at, y, 1, segment);
                if (segment > 5) on.fillRect (x, y + (segment >> 1), w, 1);
            }

            const below = [this.left + b * this.column - this.column, this.bottom + gap, this.bar + 2 * this.column, writing];
            if (labels[b] !== '') dots.draw (off, labels[b], below, 0, size, green, 3);
            else
            {
                const room = 2 * this.column - dots.widthOf (3, size) - 5 * size, w = Math.round (Math.min (0.62 * this.bar, room));       // between two labels
                const x = Math.round (below[0] + (below[2] - w) / 2), y = Math.round (below[1] + (writing - size) / 2);
                off.fillStyle = 'rgb(12 255 133 / 0.13)';
                for (const part of [0.5, 1, 1.5]) { const reach = Math.round (part * size); off.fillRect (x - reach, y - reach, w + 2 * reach, size + 2 * reach); }
                off.fillStyle = `rgb(${green.join (' ')})`;
                off.fillRect (x, y, w, size);
            }
        }
        dots.draw (off, this.name, [this.left, top, width, writing], -1, size, white);
    }

    paintBar (g, b)
    {
        const [px, py] = this.origin, [x, y, w, h] = this.segments (b, 0, Analyzer.rows), [, litTop, , litHeight] = this.segments (b, 0, this.lit[b]);
        g.clearRect (px + x, py + y, w, h);
        g.drawImage (this.dark, x, y, w, h, px + x, py + y, w, h);
        if (litHeight > 0) g.drawImage (this.bright, x, litTop, w, litHeight, px + x, py + litTop, w, litHeight);
    }

    paint (g, area, scale)
    {
        this.origin = area;
        this.prepare (area, scale);
        g.drawImage (this.dark, area[0], area[1]);
        for (let b = 0; b < Analyzer.bars; ++b) this.paintBar (g, b);
    }
}

//======================================================================================================================
/** The display of a drop-down list: the choice and an arrow. */
class List extends Drawn
{
    /** @param what  name: for the ears, choices(): the texts, chosen(): which one, text(): what to show, shorter(): the same where
                     there is no room, relevant(): whether it matters now, pick (which), before(): what to do before it opens,
                     wheel: whether the mouse wheel turns it, tip() */
    constructor (front, area, what)
    {
        super (front, area);
        this.what = what;
        const element = this.element = place (make ('button', { type: 'button', class: 'list', 'aria-haspopup': 'listbox', 'aria-expanded': false }), area);
        front.device.append (element);
        front.tips.add (element, what.tip);
        element.addEventListener ('click', async e =>
        {
            front.tips.hide();
            letGo (element, e);
            if (what.before && ! await what.before()) return;
            const choices = what.choices();
            if (choices.length > 0 && what.enabled?.() !== false) front.menu.open (element, choices, what.chosen(), which => { what.pick (which); this.refresh(); }, e);
        });
        if (what.wheel) element.addEventListener ('wheel', e =>
        {
            e.preventDefault();
            const next = limit (0, what.choices().length - 1, what.chosen() + (e.deltaY < 0 ? -1 : 1));
            if (next !== what.chosen()) { what.pick (next); this.refresh(); }
        }, { passive: false });
    }

    refresh()
    {
        const { what } = this, state = JSON.stringify ([what.text(), what.relevant?.() !== false]);
        if (state === this.state) return;
        this.state = state;
        this.element.setAttribute ('aria-label', `${what.name}: ${what.text()}`);
        this.repaint();
    }

    paint (g, area, scale)
    {
        const { what } = this, colour = what.relevant?.() !== false || this.element.matches (':hover') ? white : dim, size = dots.whole (dots.small, scale), [x, y, w, h] = area;
        sheen (g, area, scale);
        const left = x + 7.5 * scale, right = x + w - 5.5 * scale, arrow = dots.widthOf (1, size);
        dots.draw (g, '\u25bc', [right - arrow, y, arrow, h], 1, size, colour);

        // Rather cut short than smaller, so that all lists look alike
        const width = right - arrow - 1.5 * size - left, room = dots.charactersIn (width, size);
        let shown = dots.plain (what.text());
        if (shown.length > room && dots.canShow (shown)) shown = dots.cut (dots.plain (what.shorter?.() ?? shown), room);
        dots.draw (g, shown, [left, y, width, h], -1, size, colour);
    }
}

/** The list that drops down. There is one for the whole page. */
class Menu
{
    constructor()
    {
        this.element = make ('div', { class: 'menu', role: 'listbox', tabindex: -1, popover: 'manual' });
        this.canvas = make ('canvas');
        document.body.append (this.element);
        document.addEventListener ('pointerdown', e => { if (this.isOpen && ! this.element.contains (e.target)) { this.close(); if (this.owner.contains (e.target)) this.swallow = true; } }, true);
        document.addEventListener ('click', e => { if (this.swallow) { this.swallow = false; e.stopPropagation(); e.preventDefault(); } }, true);
        window.addEventListener ('resize', () => this.close());
        window.addEventListener ('scroll', () => this.close(), { passive: true });
        this.element.addEventListener ('keydown', e =>
        {
            const last = this.choices.length - 1, to = { ArrowDown: Math.min (last, this.marked + 1), ArrowUp: Math.max (0, this.marked - 1), Home: 0, End: last }[e.key];
            if (to !== undefined) this.mark (to);
            else if (e.key === 'Enter' || e.key === ' ') this.pick (this.marked);
            else if (e.key === 'Escape' || e.key === 'Tab') this.close();
            else return;
            e.preventDefault();
            e.stopPropagation();
        });
    }

    get isOpen()                                                        { return this.owner !== undefined && this.element.matches (':popover-open'); }

    /** @param click  the event that opened it: with the keyboard, the focus goes back where it came from */
    open (owner, choices, chosen, onPick, click)
    {
        Object.assign (this, { owner, choices: choices.map (dots.plain), chosen, onPick, marked: chosen, byKeyboard: click.detail === 0 });
        const ratio = window.devicePixelRatio, scale = this.scale = ratio * owner.closest ('#device').clientWidth / 900, size = this.size = dots.whole (dots.small, scale);
        const box = owner.getBoundingClientRect(), longest = Math.max (...this.choices.map (c => c.length));
        this.row = Math.round (24 * scale);
        this.canvas.width = Math.min (Math.floor (0.96 * ratio * document.documentElement.clientWidth), Math.max (Math.round (box.width * ratio), Math.round (dots.widthOf (longest, size) + 32 * scale)));
        this.canvas.height = this.row * choices.length + Math.round (8 * scale);

        const width = this.canvas.width / ratio, height = this.canvas.height / ratio, view = document.documentElement;
        const top = box.bottom + height + 6 < view.clientHeight ? box.bottom + 1 : box.top - height - 1 > 4 ? box.top - height - 1 : Math.max (4, view.clientHeight - height - 6);
        const snapped = v => Math.round (v * ratio) / ratio;
        Object.assign (this.element.style, { left: `${snapped (limit (4, Math.max (4, view.clientWidth - width - 4), box.left))}px`, top: `${snapped (top)}px`, width: `${width}px`, height: `${height}px` });
        this.element.replaceChildren (this.canvas, ...this.choices.map ((text, k) =>
        {
            const option = make ('div', { role: 'option', id: `option${k}`, 'aria-selected': k === chosen, 'aria-label': text });
            Object.assign (option.style, { top: `${(k * this.row + Math.round (4 * scale)) / ratio}px`, height: `${this.row / ratio}px` });
            option.addEventListener ('pointermove', () => this.mark (k));
            option.addEventListener ('click', () => this.pick (k));
            return option;
        }));
        this.element.setAttribute ('aria-label', owner.getAttribute ('aria-label'));
        this.element.showPopover();
        this.element.focus ({ preventScroll: true });
        owner.setAttribute ('aria-expanded', true);
        this.mark (chosen);
    }

    close()
    {
        if (! this.isOpen) return;
        this.element.hidePopover();
        this.owner.setAttribute ('aria-expanded', false);
        if (this.byKeyboard) this.owner.focus ({ preventScroll: true });
    }

    pick (which)
    {
        this.close();
        if (which >= 0) this.onPick (which);
    }

    mark (which)
    {
        this.marked = which;
        if (which >= 0) this.element.setAttribute ('aria-activedescendant', `option${which}`);
        const g = this.canvas.getContext ('2d'), { width, height } = this.canvas, { scale, size, row } = this, edge = Math.max (1, Math.round (scale));
        g.fillStyle = '#77787a';
        g.fillRect (0, 0, width, height);
        g.fillStyle = `rgb(${black.join (' ')})`;
        g.fillRect (edge, edge, width - 2 * edge, height - 2 * edge);
        this.choices.forEach ((text, k) =>
        {
            // The line under the mouse is dark on white, as such screens do it
            const y = k * row + Math.round (4 * scale), hot = k === which, ink = hot ? black : white, left = Math.round (8 * scale), start = left + Math.round (13 * scale);
            if (hot) { g.fillStyle = '#fff'; g.fillRect (edge, y, width - 2 * edge, row); }
            if (k === this.chosen) dots.draw (g, '\u25b6', [left, y, 13 * scale, row], -1, size, ink, hot ? 0 : 1);
            dots.draw (g, text, [start, y, width - start - 4 * scale, row], -1, size, ink, hot ? 0 : 1);
        });
    }
}

/** Tooltips that look like the displays. */
class Tips
{
    constructor()
    {
        this.canvas = make ('canvas', { class: 'tip', popover: 'manual', 'aria-hidden': true });
        document.body.append (this.canvas);
        window.addEventListener ('scroll', () => this.hide(), { passive: true });
    }

    add (element, text)
    {
        let waiting;
        element.addEventListener ('pointermove', e =>
        {
            if (e.pointerType !== 'mouse' || e.buttons !== 0 || this.shownFor === element) return;
            clearTimeout (waiting);
            waiting = setTimeout (() => this.show (element, text(), e.clientX, e.clientY), 700);
        });
        for (const event of ['pointerleave', 'pointerdown', 'wheel', 'keydown']) element.addEventListener (event, () => { clearTimeout (waiting); this.hide(); }, { passive: true });
    }

    show (element, text, x, y)
    {
        if (! element.isConnected || document.querySelector ('.menu:popover-open')) return;
        const ratio = window.devicePixelRatio, scale = ratio * element.closest ('#device').clientWidth / 900, size = dots.whole (dots.small, scale), lines = dots.wrap (text, 32), line = Math.round (16 * scale), rim = Math.round (12 * scale);
        const { canvas } = this, g = canvas.getContext ('2d'), view = document.documentElement;
        canvas.width = dots.widthOf (Math.max (...lines.map (l => l.length)), size) + 2 * rim;
        canvas.height = lines.length * line + rim;
        g.fillStyle = '#77787a';
        g.fillRect (0, 0, canvas.width, canvas.height);
        g.fillStyle = `rgb(${black.join (' ')})`;
        g.fillRect (1, 1, canvas.width - 2, canvas.height - 2);
        lines.forEach ((text, k) => dots.draw (g, text, [rim, (rim >> 1) + k * line, canvas.width - rim, line], -1, size, white));

        const width = canvas.width / ratio, height = canvas.height / ratio, left = x > view.clientWidth / 2 ? x - width - 12 : x + 18, top = y > view.clientHeight / 2 ? y - height - 8 : y + 20;
        Object.assign (canvas.style, { width: `${width}px`, height: `${height}px`, left: `${Math.round (limit (4, view.clientWidth - width - 4, left) * ratio) / ratio}px`, top: `${Math.round (limit (4, view.clientHeight - height - 4, top) * ratio) / ratio}px` });
        canvas.showPopover();
        this.shownFor = element;
    }

    hide()
    {
        if (this.shownFor === undefined) return;
        this.canvas.hidePopover();
        this.shownFor = undefined;
    }
}

//======================================================================================================================
/** Drawn around (0, 0), about 2 wide. */
const signs = {
    record: (g, lit) => { if (lit) g.roundRect (-0.75, -0.75, 1.5, 1.5, 0.2); else g.arc (0, 0, 0.8, 0, 2 * Math.PI); g.fill(); },
    play: (g, lit) =>
    {
        if (lit) g.roundRect (-0.75, -0.75, 1.5, 1.5, 0.2);
        else { g.moveTo (-0.62, 0); g.arcTo (-0.62, -0.9, 0.98, 0, 0.14); g.arcTo (0.98, 0, -0.62, 0.9, 0.14); g.arcTo (-0.62, 0.9, -0.62, 0, 0.14); g.closePath(); }
        g.fill();
    },
    noise: g =>                                                         // a line that shakes at first and then comes to rest
    {
        [[-1.05, 0], [-0.88, 0], [-0.68, -0.78], [-0.42, 0.74], [-0.16, -0.52], [0.06, 0.30], [0.22, 0], [1.05, 0]].forEach (([x, y]) => g.lineTo (x, y));
        g.lineWidth = 0.24;
        g.stroke();
    },
    hear: g =>
    {
        g.ellipse (0, 0.12, 0.86, 0.90, 0, Math.PI, 2 * Math.PI);
        g.lineWidth = 0.26;
        g.lineCap = 'butt';
        g.stroke();
        g.beginPath();
        g.roundRect (-1.02, 0.08, 0.50, 0.86, 0.18);
        g.roundRect (0.52, 0.08, 0.50, 0.86, 0.18);
        g.fill();
    },
    download: g =>
    {
        g.roundRect (-0.14, -0.98, 0.28, 0.95, 0.06);
        g.moveTo (-0.60, -0.12);
        g.lineTo (0.60, -0.12);
        g.lineTo (0, 0.54);
        g.closePath();
        g.fill();
        g.beginPath();
        g.moveTo (-0.92, 0.42);
        g.lineTo (-0.92, 0.88);
        g.lineTo (0.92, 0.88);
        g.lineTo (0.92, 0.42);
        g.lineWidth = 0.25;
        g.stroke();
    },
};

/** A round button with a lens over a lamp. */
class Lamp
{
    /** @param what  name, sign, colour, isLit(), isEnabled(), press(), tip() */
    constructor (front, x, y, radius, what)
    {
        Object.assign (this, { front, x, y, radius, what, lit: undefined, enabled: undefined });
        const reach = radius + 8, element = this.element = place (make ('button', { type: 'button', class: 'lamp', 'aria-label': what.name }), [x - reach, y - reach, 2 * reach, 2 * reach]);
        front.device.append (element);
        front.tips.add (element, what.tip);
        element.addEventListener ('click', e => { front.tips.hide(); letGo (element, e); if (what.isEnabled?.() !== false) what.press(); });
        for (const event of ['pointerenter', 'pointerleave', 'pointerdown', 'pointerup']) element.addEventListener (event, () => requestAnimationFrame (() => front.paintLamps()));
    }

    /** Returns whether it looks different now. */
    refresh()
    {
        const lit = this.what.isLit(), enabled = this.what.isEnabled?.() !== false, changed = lit !== this.lit || enabled !== this.enabled;
        if (! changed) return false;
        Object.assign (this, { lit, enabled });
        this.element.setAttribute ('aria-pressed', lit);
        this.element.setAttribute ('aria-disabled', ! enabled);
        return true;
    }

    paint (g)
    {
        const { x, y, radius: r, lit } = this, [red, green, blue] = this.what.colour, light = (alpha, by = 1, whiter = 0) => `rgb(${[red, green, blue].map (v => Math.round ((v + (255 - v) * whiter) * by)).join (' ')} / ${alpha})`;
        const disc = (radius, fill) => { g.fillStyle = fill; g.beginPath(); g.arc (x, y, radius, 0, 2 * Math.PI); g.fill(); };
        const down = this.element.matches (':active') && this.enabled, over = this.element.matches (':hover') && this.enabled;
        if (lit)
        {
            // What the lamp throws on the metal around it, and the lamp behind the lens
            const spill = g.createRadialGradient (x, y, 0, x, y, 2.1 * r), lamp = g.createRadialGradient (x, y, 0, x, y, r);
            for (const [at, alpha] of [[0, 0.75], [0.55, 0.38], [1, 0]]) spill.addColorStop (at, light (alpha));
            disc (2.1 * r, spill);
            lamp.addColorStop (0, light (1, 1, 0.55));
            lamp.addColorStop (0.55, light (1));
            lamp.addColorStop (1, light (0.88, 0.72));
            disc (r, lamp);
        }
        if (down || over) disc (r, down ? 'rgb(0 0 0 / 0.3)' : 'rgb(255 255 255 / 0.09)');

        const sign = (shift, colour) =>
        {
            g.save();
            g.translate (x, y + (down ? 0.6 : 0) + shift);
            g.scale (0.4 * r, 0.4 * r);
            g.fillStyle = g.strokeStyle = colour;
            g.lineCap = g.lineJoin = 'round';
            g.beginPath();
            signs[this.what.sign] (g, lit);
            g.restore();
        };
        if (! lit) sign (-0.8, 'rgb(0 0 0 / 0.5)');
        sign (0, lit ? 'rgb(20 10 6 / 0.88)' : `rgb(233 228 218 / ${this.enabled ? 0.88 : 0.35})`);
    }
}

//======================================================================================================================
/** The clock and two lines of text. */
class Display extends Drawn
{
    /** @param what  read(): { time, state, detail, dot }, press (element, event), drag (event), tip() */
    constructor (front, area, what)
    {
        super (front, inside (area, 3));
        this.what = what;
        const element = this.element = place (make ('button', { type: 'button', class: 'display', 'aria-label': 'Takes', 'aria-haspopup': 'listbox', draggable: true }), area);
        front.device.append (element);
        front.tips.add (element, what.tip);
        element.addEventListener ('click', e => { front.tips.hide(); letGo (element, e); what.press (element, e); });
        element.addEventListener ('dragstart', e => { front.tips.hide(); what.drag (e); });
        this.speaking = document.body.appendChild (make ('p', { role: 'status', class: 'unseen' }));
    }

    refresh()
    {
        const now = this.what.read(), state = JSON.stringify (now);
        if (state === this.state) return;
        const said = `${now.state} ${now.detail}`.trim();
        if (said !== this.said) this.speaking.textContent = this.said = said;
        this.state = state;
        this.now = now;
        this.repaint();
    }

    paint (g, area, scale)
    {
        if (this.now === undefined) return;
        const { time, state, detail, dot } = this.now, [x, y, w] = area, size = dots.whole (dots.small, scale), left = x + 10 * scale, width = w - 14 * scale;
        const line = k => [left, y + (36 + 17 * k) * scale, width, 14 * scale];
        sheen (g, area, scale);
        dots.draw (g, time, [left, y, width, 36 * scale], -1, dots.whole (3.2, scale), white);
        const lines = state === '' ? dots.wrap (detail, dots.charactersIn (width, size)) : [state, detail];
        lines.slice (0, 2).forEach ((text, k) => dots.draw (g, text, line (k), -1, size, white));
        if (dot)
        {
            g.fillStyle = '#ff3524';
            g.beginPath();
            g.arc (x + w - 14 * scale, y + 43 * scale, 4 * scale, 0, 2 * Math.PI);
            g.fill();
        }
    }
}

//======================================================================================================================
export class Front
{
    drawn = [];
    lamps = [];
    lists = [];
    scale = 0;                                                          // pixels per unit
    tips = new Tips();
    menu = new Menu();
    #last = 0;

    /** @param settings  knobs, key and scale to start with
        @param on        what to call when somebody turns or chooses something: knob (which, value), key (which), scale (which)
        @param deck      descriptions for everything below: see main.js */
    constructor (device, settings, on, deck)
    {
        this.device = device;
        const [lampLayer, glassLayer] = [0, 1].map (() => device.appendChild (make ('canvas', { 'aria-hidden': true })));
        this.lampLight = lampLayer.getContext ('2d');
        this.glass = glassLayer.getContext ('2d');

        this.input = new Analyzer (this, [40, 88, 402, 120], 'INPUT');
        this.output = new Analyzer (this, [458, 88, 402, 120], 'OUTPUT');
        const { key, scale } = settings, chosen = { key, scale };
        const choice = (what, area, texts, more) => new List (this, area, { name: what === 'key' ? 'Key' : 'Scale', choices: () => texts, chosen: () => chosen[what], text: () => texts[chosen[what]], wheel: true,
                                                                            pick: which => { chosen[what] = which; on[what] (which); this.refreshLists(); }, ...more });
        this.lists.push (choice ('key', [584, 36, 68, 28], keys, { relevant: () => chosen.scale !== 0, tip: () => 'The key of the song, for autotune and robot' }),
                         choice ('scale', [676, 36, 176, 28], scales, { shorter: () => scales[chosen.scale].replace ('Pentatonic', 'Penta.').replace ('Harmonic', 'Harm.'), tip: () => 'The notes autotune and robot may use. Chromatic allows all' }));
        this.knobs = knobs.map ((_, k) => new Knob (this, k, settings.knobs[k], value => on.knob (k, value)));

        const below = ([x, y, w, h]) => [x, y + deckTop, w, h];
        this.lamps.push (new Lamp (this, 74.9, 54 + deckTop, 24, deck.record), new Lamp (this, 151.1, 54 + deckTop, 17, deck.play));
        this.display = new Display (this, below ([192, 19, 204, 76]), deck.display);
        this.lamps.push (new Lamp (this, 438, 54 + deckTop, 17, deck.noise), new Lamp (this, 511.2, 54 + deckTop, 17, deck.hear), new Lamp (this, 584.4, 54 + deckTop, 17, deck.download));
        this.lists.push (new List (this, below ([628, 27, 234, 26]), deck.microphone), new List (this, below ([628, 76, 234, 26]), deck.speaker));

        // As many pixels as the screen really has there, or else the dots would blur
        const watcher = new ResizeObserver (([entry]) =>
        {
            const box = entry.devicePixelContentBoxSize?.[0], width = box?.inlineSize ?? Math.round (entry.contentRect.width * devicePixelRatio), height = box?.blockSize ?? Math.round (entry.contentRect.height * devicePixelRatio);
            for (const layer of [lampLayer, glassLayer]) Object.assign (layer, { width, height });
            this.scale = width / 900;
            this.drawn.forEach (d => d.repaint());
            this.paintLamps();
        });
        try { watcher.observe (glassLayer, { box: 'device-pixel-content-box' }); }
        catch { watcher.observe (glassLayer); }
        document.fonts?.ready.then (() => this.lists.forEach (l => l.repaint()));
    }

    pixels ([x, y, w, h])
    {
        const s = this.scale, left = Math.round (x * s), top = Math.round (y * s);
        return [left, top, Math.round ((x + w) * s) - left, Math.round ((y + h) * s) - top];
    }

    paintLamps()
    {
        const g = this.lampLight;
        g.setTransform (1, 0, 0, 1, 0, 0);
        g.clearRect (0, 0, g.canvas.width, g.canvas.height);
        g.scale (this.scale, this.scale);
        this.lamps.forEach (l => l.paint (g));
    }

    refreshLists()                                                      { this.lists.forEach (l => l.refresh()); }

    /** Call this once per picture on the screen.
        @param levels  15 for the input and 15 for the output, or nothing when there is no sound */
    refresh (levels)
    {
        // A fast screen shows 240 pictures a second, which would only keep the computer busy
        const time = performance.now(), seconds = 0.001 * (time - this.#last);
        if (seconds < 1 / 62) return false;
        this.#last = time;
        this.input.advance (levels?.subarray (0, 15) ?? null, Math.min (0.25, seconds));
        this.output.advance (levels?.subarray (15, 30) ?? null, Math.min (0.25, seconds));
        this.display.refresh();
        this.refreshLists();
        if (this.lamps.map (l => l.refresh()).includes (true)) this.paintLamps();
        return true;
    }
}
