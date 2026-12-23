// Letters and figures made of white dots, five across and seven down, as on a small LCD screen: the ones of
// plugin/DotText.cpp. Everything here is counted in the pixels of the screen, so that every dot looks the same.

// Seven rows of five dots for each sign from the space on, one digit of base 32 per row, the leftmost dot being the highest bit
const table =
    '00000004444404aaa0000aavavaa4fke5u4op248j3cik8lid44800002488842842224804lel40044v4400000c48000v00000000cc01248g0ehhhhhe4c4444eeh168gv' +
    'eh161he26aiv22vggu1heehguhhev124888ehhehheehhf1he0cc0cc00cc0c48248g84200v0v008421248eh12404eh1dlleehhvhhhuhhuhhuehgggheuhhhhhuvgguggv' +
    'vggugggehgnhhehhhvhhhv44444v11111hehikokihggggggvhrlhhhhhhpljhhehhhhheuhhugggehhhliduhhukihehge1hev444444hhhhhhehhhhha4hhhhlrhhha4ahh' +
    'hha4444v1248gve88888e0g84210e22222e4ah0000000000v842000000e1fhfgguhhhu00egghe11fhhhf00ehvge698s8880fhhf1eggmphhh40c444e20622icggikoki' +
    'c44444e00qllhh00mphhh00ehhhe00uhugg00fhf1100mpggg00ege1u88s889600hhhjd00hhha400hhlla00ha4ah00hhf1e00v248v244844244444448442448008l200';
const rows = new Map();
for (let k = 0; k < 95; ++k) rows.set (String.fromCharCode (32 + k), [...table.slice (7 * k, 7 * k + 7)].map (digit => parseInt (digit, 32)));
for (const [sign, code] of [['\u2026', '000000l'], ['\u25bc', '00ve400'], ['\u25b6', '8cefec8']]) rows.set (sign, [...code].map (digit => parseInt (digit, 32)));

export const small = 1.6, large = 2.2;                                  // the distance between two dots, in units of the front

/** The text in letters that there are dots for: "Intel(R)" for the sign, "e" for an e with an accent. */
export const plain = text => text.normalize ('NFD').replace (/[\u0300-\u036f]/g, '').replaceAll ('\u00ae', '(R)').replaceAll ('\u2122', '(TM)').replaceAll ('\u00df', 'ss')
    .replace (/[\u2012-\u2015\u2212]/g, '-').replace (/[\u2018\u2019]/g, "'").replace (/[\u201c\u201d]/g, '"').replaceAll ('\u266f', '#').replaceAll ('\u00a0', ' ');

/** False for scripts such as Chinese, for which five by seven dots are not enough. */
export const canShow = text => [...text].every (sign => rows.has (sign));

export const widthOf = (characters, pitch) => characters > 0 ? (6 * characters - 1) * pitch : 0;
export const charactersIn = (width, pitch) => Math.max (0, Math.floor ((width / pitch + 1) / 6 + 0.001));

/** The text itself, or as much of it as goes into so many characters, with three dots at the end. */
export const cut = (text, characters) => text.length <= characters ? text : text.slice (0, Math.max (0, characters - 1)).replace (/[ (]+$/, '') + '\u2026';

/** The nearest distance between dots that is a whole number of pixels. */
export const whole = (pitch, scale) => Math.max (1, Math.round (pitch * scale));

/** Breaks a text into lines of at most so many characters, between words. */
export function wrap (text, perLine)
{
    const lines = [''];
    for (const word of plain (text).split (' '))
    {
        const line = lines.at (-1);
        if (line !== '' && line.length + 1 + word.length > perLine) lines.push (word);
        else lines[lines.length - 1] = line === '' ? word : `${line} ${word}`;
    }
    return lines;
}

const mixed = ([r, g, b], alpha) => `rgb(${r} ${g} ${b} / ${alpha})`;

/** The colour of the light around a lamp is deeper than that of the lamp. */
function deeper ([r, g, b])
{
    const top = Math.max (r, g, b), low = Math.min (r, g, b);
    if (top === low) return [r, g, b];
    const more = Math.min (1, 2.2 * (top - low) / top) / ((top - low) / top);
    return [r, g, b].map (v => Math.round (top - (top - v) * more));
}

/** One line of text. It gets smaller if it does not fit, and is cut short if it still does not.
    @param area    x, y, width and height in pixels
    @param side    -1: at the left, 0: in the middle, 1: at the right
    @param size    the distance from one dot to the next, a whole number of pixels
    @param colour  red, green and blue */
export function draw (g, original, [x, y, width, height], side, size, colour, glow = 1)
{
    let text = plain (original);
    if (! canShow (text))
    {
        g.save();
        g.beginPath();
        g.rect (x, y, width, height);
        g.clip();
        g.fillStyle = mixed (colour, 1);
        g.font = `bold ${9 * size}px "National Park", sans-serif`;
        g.textBaseline = 'middle';
        g.textAlign = ['left', 'center', 'right'][side + 1];
        g.fillText (original, x + width * (side + 1) / 2, y + height / 2);
        g.restore();
        return;
    }

    while (size > 2 && widthOf (text.length, size) > width) --size;
    text = cut (text, charactersIn (width, size));

    // A dot takes up 0.88 of the distance to the next one. Where that is no whole number of pixels, the last one is half lit.
    const full = size > 2 ? Math.floor (0.88 * size + 0.02) : size, rest = 0.88 * size - full, rings = Math.min (3, size);
    const left = Math.round (x + (width - widthOf (text.length, size)) * (side + 1) / 2), top = Math.round (y + (height - 7 * size) / 2);
    const dots = [];
    [...text].forEach ((sign, k) => rows.get (sign).forEach ((row, dy) =>
    {
        for (let dx = 0; dx < 5; ++dx) if ((row >> (4 - dx)) & 1) dots.push ([left + (6 * k + dx) * size, top + dy * size]);
    }));

    if (glow > 0)
    {
        g.fillStyle = mixed (deeper (colour), 0.055 * glow / rings);    // many of these overlap where the strokes are
        for (let ring = 1; ring <= rings; ++ring)
        {
            const reach = Math.round (ring * size / rings);
            for (const [dx, dy] of dots) g.fillRect (dx - reach, dy - reach, full + 2 * reach, full + 2 * reach);
        }
    }
    if (rest > 0.05)
    {
        g.fillStyle = mixed (colour, rest);
        for (const [dx, dy] of dots) g.fillRect (dx, dy, full + 1, full + 1);
    }
    g.fillStyle = mixed (colour, 1);
    for (const [dx, dy] of dots) g.fillRect (dx, dy, full, full);
}
