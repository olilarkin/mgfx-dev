// Moon Song · a moving study of The 5000 Spirits or the Layers of the Onion.
// Space pauses, drag horizontally to wind through one 16-second revolution.
{
    const { sin, cos, PI, hypot, atan2 } = Math, tau = PI * 2;
    const speed = mgfx.param("speed", { default: 1, min: 0, max: 3 });
    const ink = "#3a255d", violet = "#642881", wine = "#ac306b", red = "#d73446";
    const pink = "#e980ac", shell = "#ffc2d5", paper = "#fff1ce", gold = "#ffba32";
    const lemon = "#ffe375", orange = "#f76b2e", jade = "#098680", lime = "#b7d65a";
    const mint = "#8ae4bd", pool = "#37c3ca", blue = "#295393", night = "#33226b";
    type Paint = string | CanvasGradient;

    // Cache the pen drawings. Only the moving outlines need rebuilding each frame.
    const drawings = new Map<string, Path2D>();
    function path(d: string) {
        let p = drawings.get(d);
        if (!p) {
            p = new Path2D(d);
            drawings.set(d, p);
        }
        return p;
    }
    function paint(p: Path2D, color: Paint | null, width = 2, edge = ink) {
        if (color) { ctx.fillStyle = color; ctx.fill(p); }
        if (width) { ctx.strokeStyle = edge; ctx.lineWidth = width; ctx.stroke(p); }
    }
    function shape(d: string, c: Paint, w = 2, edge = ink) {
        paint(path(d), c, w, edge);
    }
    function pen(d: string, c = ink, w = 1.5) {
        paint(path(d), null, w, c);
    }
    function oval(x: number, y: number, rx: number, ry: number, c: Paint, w = 0, edge = ink) {
        ctx.beginPath();
        ctx.ellipse(x, y, rx, ry, 0, 0, tau);
        ctx.fillStyle = c;
        ctx.fill();
        if (w) { ctx.strokeStyle = edge; ctx.lineWidth = w; ctx.stroke(); }
    }
    function place(x: number, y: number, angle = 0, sx = 1, sy = sx) {
        ctx.save();
        ctx.translate(x, y);
        ctx.rotate(angle);
        ctx.scale(sx, sy);
    }
    function wash(y0: number, y1: number, ...colors: string[]) {
        const g = ctx.createLinearGradient(0, y0, 0, y1);
        colors.forEach((c, i) => g.addColorStop(i / (colors.length - 1), c));
        return g;
    }

    // The upper plate uses sleeve coordinates, from (204,176) to (751,723).
    const blush = "#f3cae0", pearl = "#fbebee", plum = "#471f65", lilac = "#9680bc";
    const azure = "#77bfd8", grassGreen = "#73aa64", iris = "#343577";

    function sky(t: number, margin: number) {
        place(478, 176);
        for (const sign of [-1, 1]) {
            place(0, 0, 0, sign, 1);
            const day = sign < 0;
            const colors = day ? [red, orange, gold, paper, shell, blush, lemon, gold, red]
                               : [night, violet, "#434990", blue, "#4579ac", "#5358ae", night];
            // Fan out from a second, smaller point below the wings.
            for (const y of [0, 171]) {
                place(0, y);
                const r = 900 + 2 * margin;
                const g = ctx.createLinearGradient(255, y ? 0 : -20, 0, y ? 93 : 135);
                colors.forEach((c, i) => g.addColorStop(i / (colors.length - 1), c));
                ctx.fillStyle = g;
                if (y) {
                    ctx.beginPath();
                    ctx.moveTo(0, 0);
                    ctx.lineTo(r, r * .27);
                    ctx.lineTo(r, r);
                    ctx.lineTo(0, r);
                    ctx.fill();
                } else ctx.fillRect(0, -margin - 1, r, r + margin);
                for (let i = y ? 5 : -22; i < 30; i++) {
                    const a = i * PI / 59;
                    const b = a + .036 + .014 * sin(2 * t + i * 6.8);
                    ctx.beginPath();
                    ctx.moveTo(0, 0);
                    ctx.lineTo(r * cos(a), r * sin(a));
                    ctx.lineTo(r * cos(b), r * sin(b));
                    ctx.globalAlpha = .12 + .06 * cos(i * 5 + t);
                    ctx.fillStyle = colors[(i + 24) % colors.length];
                    ctx.fill();
                }
                ctx.globalAlpha = 1;
                ctx.restore();
            }
            ctx.restore();
        }
        ctx.restore();
        shape("M169 454 Q214 413 225 307 Q253 352 314 335 Q301 358 270 377 C341 338 394 372 469 299 L484 345 Q368 368 317 398 L365 356 Q297 393 277 471 Q258 389 169 454Z", "#e697a3", 0);
        shape("M230 388 Q263 360 313 357 L262 391 Q326 354 439 317 L446 351 Q391 355 318 398 L370 354 Q313 382 279 434 Q285 396 317 373 L260 408Z", "#c4315b", 0);
        shape("M483 338 Q574 333 653 416 C705 451 725 397 798 484 Q761 403 722 326 L591 284Z", "#564088", 0);
        shape("M565 303 Q584 344 667 379 L597 360 L665 406 Q573 351 521 353Z", "#9d3e74", 0);
        oval(389, 397 + 4 * sin(t), 23, 23, "#aece56", .65, "#cd964d");
        place(599, 394 + 4 * cos(t), .12 * sin(t * 2));
        shape("M-23 -7 C-12 -34 26 -29 23 3 C22 26 -10 32 -23 10 C-1 27 16 -14 -7 -15 Q-16 -16 -23 -7Z", red, .7, wine);
        ctx.restore();
        const stars = [[605,304,6],[615,323,10],[626,345,8],[608,349,12],[581,357,7],
            [619,364,6],[630,374,6],[646,371,7],[665,371,9],[678,391,6],[653,400,10],
            [544,364,9],[555,375,7],[522,419,8],[547,414,6],[560,405,8],[554,431,10],
            [537,453,10],[601,433,9],[578,417,4],[418,437,10]];
        stars.forEach(([x, y, r], i) => {
            place(x, y, .35 * sin(i + t), r * (.098 + .014 * sin(i + t * 3)));
            shape("M0 -11 L3 -5 L10 -6 L7 0 L10 6 L3 5 L0 11 L-3 5 L-10 6 L-7 0 L-10 -6 L-3 -5Z", i === 20 ? gold : lemon, .6, orange);
            ctx.restore();
        });
    }

    // Long primaries along the outer edges, then small scalloped coverts.
    function wing(day: boolean, t: number) {
        const edge = day ? "#bc3a7b" : ink;
        const inks = day ? [pearl, blush, "#ed96b8", "#db5494", "#f7d365"]
                         : ["#59b075", "#38206e", "#a9ce56", "#63bda3", lemon];
        place(478, 273, 0, day ? 1 : -1, 1);
        ctx.rotate(.026 * sin(2 * t));
        ctx.translate(-478, -273);
        shape("M218 386 C217 304 311 175 392 187 C432 193 361 242 422 262 Q447 275 466 263 L460 339 Q411 334 362 291 Q330 273 302 321Z", inks[day ? 2 : 1], 2, edge);
        for (let row = 0; row < 3; row++) {
            const rowInks = day ? [[0,0,1],[2,0,3],[4,2,1]][row]
                                : [[0,2,4,0,1],[1,1,2,3,4],[2,3,1,4]][row];
            for (let i = 16; i >= 0; i--) {
                const u = i / 16;
                const x = 291 + u * 156 - 3 * sin(u * 6), y = 257 - 39 * sin(PI * u) + 32 * u;
                const length = 1 - row * .255;
                const dx = (-73 + 67 * u + 6 * sin(u * 7)) * length;
                const dy = (146 - 93 * u - 27 * sin(u * 6.3) - 13 * sin(PI * u) + 7 * sin(i * 3.3) + 5 * sin(i * .6 + t * 2)) * length;
                const c = rowInks[i % rowInks.length];
                place(x, y, -atan2(dx, dy), .9 + .2 * sin(i * 4), hypot(dx, dy) / 100);
                shape("M-8 -3 Q-19 57 -3 98 Q0 104 3 98 Q15 70 9 2Z", inks[c], 1.3, edge);
                shape("M-7 23 Q-6 69 -1 76 Q5 65 7 28Z", inks[(c + 1) % 5], .55, edge);
                pen("M0 17 Q-4 61 0 92", day ? pink : iris, .65);
                ctx.restore();
            }
        }
        shape("M219 378 C223 297 309 182 391 186 C437 190 356 247 433 263 Q392 260 366 226 C336 224 238 311 219 378Z", day ? blush : night, 1.4, edge);
        pen("M220 359 C244 259 340 177 394 190 Q407 193 400 211", day ? pearl : mint, 3.3);
        pen("M249 312 Q309 228 375 217 M272 275 Q323 215 376 209", day ? pink : jade, 1);
        for (let i = 0; i < 15; i++) {
            oval(325 + i * 5, 216 - i * 3.7 + .17 * i * i, 1.65, 1, day ? wine : pool);
        }
        // The outer pinions meet the tall capitals on the horizon.
        shape("M279 255 C238 292 211 374 219 393 Q223 397 230 365 Q239 323 279 255Z", inks[0], 1, edge);
        pen("M221 375 Q235 324 256 298", inks[2], 1.4);
        ctx.restore();
    }

    function halo(t: number) {
        oval(481, 234, 50, 50, lemon, 1.3, wine);
        place(481, 234, t / 30);
        for (let i = 0; i < 30; i++) {
            ctx.rotate(tau / 30);
            shape("M-6 -33 L-1 -48 L3 -43 L6 -46 L6 -31Z", red, .7, red);
            shape("M-5 -27 L-2 -37 L0 -33 L4 -40 L5 -27Z", gold, .7, gold);
        }
        ctx.restore();
        oval(481, 234, 35, 35, red);
        oval(481, 234, 29, 29, gold);
    }

    // One small illuminated scale per sample on the tapering S-shaped tail.
    function tail(t: number) {
        const body = path("M448 331 C462 368 506 366 487 389 C480 398 434 403 439 425 Q442 439 496 439 Q459 447 527 446 C490 442 541 443 510 437 L462 426 C438 404 542 426 532 367 Q528 340 505 312Z");
        paint(body, ink, 2);
        ctx.save();
        ctx.clip(body);
        place(0, 3 * sin(3 * t));
        const colors = [gold, lilac, mint, pink, lemon, blue, jade];
        for (let row = 0; row < 31; row++) {
            for (let i = 0; i < 20; i++) {
                const x = 437 + i * 5 + 2.7 * sin(row * 2 + i);
                const y = 315 + row * 4.5 + 1.4 * cos(i * 4.5);
                oval(x, y, 3.3, 3.2, colors[(i * 3 + row * row + row) % 7], .65);
                oval(x, y - .5, 1.6, 1.5, (i + row) % 4 ? ink : lemon);
            }
        }
        ctx.restore();
        ctx.restore();
        pen("M460 353 C516 377 499 394 468 402 Q427 416 457 427 L505 438 M525 361 Q543 397 483 409", gold, 1.3);
    }


    function globe(t: number) {
        const disk = new Path2D();
        disk.addCircle(478, 321, 33);
        paint(disk, azure, 1.6);
        ctx.save();
        ctx.clip(disk);
        // Scroll two copies of the land inside the circular mask.
        for (const x of [-96, 0]) {
            place(x + 96 * t / tau, 0);
            const land = "#b1cf65", shore = "#729758";
            shape("M440 305 L449 296 L455 297 L463 292 L475 299 L470 304 L467 308 L471 311 L465 313 L461 319 L467 324 L463 326 L455 320 L450 312 L445 310Z", land, .8, shore);
            shape("M463 323 L471 322 L477 327 L473 333 L469 335 L467 344 L464 340 L462 333 L459 329Z", land, .8, shore);
            shape("M479 312 L483 307 L482 303 L487 298 L488 305 L498 294 L500 299 L518 300 L514 311 L505 314 L502 324 L498 318 L494 319 L488 314 L490 318 L501 323 L493 329 L490 339 L485 340 L484 330 L478 328 L477 321 L482 317 L486 318 L485 312Z", land, .8, shore);
            shape("M500 337 L507 332 L512 336 L508 342 L500 341Z M467 294 L480 290 L475 299Z", land, .8, shore);
            ctx.restore();
        }
        ctx.restore();
        pen("M450 310 Q457 291 479 291 M459 345 Q480 359 500 342", paper, 1);
    }

    function figure(t: number) {
        halo(t);
        tail(t);
        const sun = "#e9c94e";
        // Left arm and ankh, right arm and the winding serpent.
        shape("M474 271 Q460 271 454 266 Q445 264 435 269 Q429 272 400 269 Q392 255 382 239 L389 225 Q398 213 391 216 L381 225 L382 207 Q380 201 377 207 L375 222 L371 211 Q368 208 369 223 L364 214 Q360 213 363 225 L360 218 Q355 219 363 239 Q373 278 389 287 Q413 296 442 288 Q436 322 460 340 L482 315Z", sun, 1.25);
        shape("M477 280 Q490 271 506 268 Q520 263 540 272 Q556 271 562 245 Q567 221 580 220 C591 216 610 228 620 222 Q630 223 622 227 L607 229 Q628 230 628 234 L606 233 Q621 237 615 240 Q598 239 587 230 Q580 251 576 281 Q573 302 551 288 L525 285 Q540 312 506 331 L480 316Z", blush, 1.5);
        pen("M506 276 C530 272 523 294 517 294 C530 304 519 319 509 308 Q522 310 513 298", violet, 2.2);
        pen("M367 223 L370 236 M382 227 L375 235 M607 230 L599 229", wine, 1);
        shape("M373 217 C358 185 393 184 377 217 L386 217 L386 222 L377 222 L377 245 L373 245 L373 222 L362 222 L362 217Z M375 215 Q381 195 375 196 Q369 196 375 215Z", orange, 1.25, wine);
        pen("M375 216 L375 243 M364 219 L384 219", lemon, 1.3);
        const snake = "M516 313 C548 332 521 269 552 274 C571 277 544 295 551 266 C572 276 563 314 551 304 C531 281 592 310 574 273 C548 223 599 245 637 242";
        pen(snake, plum, 10);
        pen(snake, "#92bd46", 7);
        for (let i = 0; i < 13; i++) {
            oval(578 + i * 4.65, 241 + 3 * sin(i * .21), 1.25, 2.6, iris);
            oval(531 + i * .8, 314 - i * 3, 1.4, 1.5, ink);
        }
        for (let i = 0; i < 19; i++) {
            const a = i * .29;
            oval(557 + 11 * cos(a), 288 + 11 * sin(a), 1.1, 1.4, iris);
        }
        pen("M565 242 Q568 251 576 267 M546 276 Q537 274 537 286 M545 296 Q552 307 563 303", lemon, 1.2);
        shape("M628 241 Q641 231 656 244 Q646 255 629 245Z", lemon, 1.2);
        oval(644, 241, 2.6, 1.8, wine);
        pen("M639 246 L656 244 M647 246 L657 250 L663 248 M657 250 L660 254", wine, 1);
        // Back-to-back profiles, with a lock of hair between the necks.
        shape("M469 223 Q447 220 457 239 L458 242 L453 248 L459 248 L457 252 L460 254 L458 256 L460 262 Q461 266 471 263 L469 272 Q485 293 488 268 L493 234Z", sun, 1.3);
        shape("M478 228 L502 229 L501 240 L507 248 L502 249 L504 252 L501 254 L503 256 L501 262 Q500 265 492 263 Q494 271 506 268 C490 283 519 279 512 291 Q506 300 500 291 Q508 298 506 289 C500 285 479 294 477 279Z", blush, 1.3);
        shape("M455 237 Q462 226 468 239 Q461 235 456 240Z M491 238 Q499 227 504 239 Q497 235 491 238Z", ink, .6);
        pen("M459 240 L466 240 M494 240 L501 241 M457 254 L464 253 M496 254 L503 254", wine, 1.4);
        oval(461, 240, 1.6, 1.6, ink);
        oval(498, 240, 1.6, 1.6, ink);
        shape("M470 230 C459 251 484 245 474 263 C467 272 487 280 470 289 Q460 294 460 284 Q462 281 467 285 C458 274 447 289 458 296 L505 299 C511 276 474 288 491 265 C503 247 479 247 493 230Z", pink, 1.1, wine);
        pen("M475 233 C462 254 490 245 479 265 S487 286 468 293 M491 289 C465 275 498 264 484 249 Q476 241 485 233", lemon, 2);
        pen("M489 253 Q502 251 496 245 Q487 240 493 235 M482 277 C479 263 490 263 479 253 Q470 245 478 233", wine, 2.4);
        // Sun star, turban and striped headdress.
        shape("M458 232 L451 221 L458 222 L461 213 L466 221 L472 218 L469 228 L488 225 Q492 206 508 219 L513 234Z", gold, 1.2, wine);
        shape("M470 231 C462 218 481 207 490 220 L493 232Z", lilac, 1.4);
        for (let i = 0; i < 8; i++) {
            place(488 + i * 2.5, 216 + i * i * .16, -.36);
            pen("M0 0 L1 12", [red, pearl, iris, jade][i % 4], 2.5);
            ctx.restore();
        }
        shape("M465 213 L471 226 L457 217 L472 218 L460 227Z", lemon, .8, wine);
        pen("M399 273 Q426 276 437 270 M367 239 Q375 269 392 283 M588 228 Q598 233 606 232", paper, 1.1);
        pen("M479 236 C468 253 495 247 483 269 Q479 282 497 283 M463 287 Q478 286 472 271", red, 1.3);
        oval(479, 222, 6, 6, wine, 1);
        oval(479, 222, 3.5, 3.5, pool, .8);
        oval(478, 221, 1.5, 1.5, paper);
        pen("M458 233 Q479 230 509 234", ink, 2);
        globe(t);
    }


    // Draw the letterforms in a 50 × 100 grid. Each cap has its own height
    // and slant, including the little letters cupped under the eye.
    const letters: Record<string, string> = {
        T: "M0 26 Q2 -4 13 3 Q24 9 44 2 Q51 3 48 26 Q35 14 31 21 C22 53 45 67 31 99 L15 98 C29 69 9 54 18 21 Q10 15 0 26Z",
        H: "M0 1 Q13 1 16 13 L14 39 Q23 45 34 39 Q39 22 29 5 L47 1 C54 32 37 63 50 99 L33 96 Q38 72 33 53 Q23 47 15 54 Q23 86 15 99 L0 96 C10 70 -6 33 0 1Z",
        E: "M47 24 Q9 3 18 42 Q23 47 40 33 L40 55 Q5 48 19 83 Q39 85 48 65 Q54 98 33 99 L0 96 C14 71 -5 39 5 7 Q39 -6 47 24Z",
        I: "M0 5 Q15 10 46 2 L47 15 L34 20 C23 44 43 62 35 82 L49 87 L48 99 L1 98 L3 87 L14 83 Q20 69 11 20 L0 17Z",
        N: "M1 99 Q12 59 0 4 Q14 -2 17 10 L36 73 Q31 45 34 7 L49 0 Q38 38 50 98 Q34 103 31 90 L13 32 Q19 62 16 97Z",
        C: "M49 32 Q33 40 32 27 C31 6 13 15 15 52 C18 93 38 98 35 65 Q49 54 49 75 C43 118 1 106 1 51 Q1 1 23 3 Q43 -4 49 32Z",
        R: "M2 6 C68 -16 53 45 29 49 Q54 56 48 98 L33 93 Q39 65 15 54 L18 100 L1 97 Q10 53 2 6Z M15 18 L16 42 Q43 19 15 18Z",
        D: "M1 3 C68 -14 64 108 2 99 Q11 47 1 3Z M16 17 Q22 48 16 85 C41 85 43 20 16 17Z",
        B: "M2 5 C44 -9 63 19 32 45 C60 45 55 109 1 97 Q9 59 2 5Z M15 16 L17 39 Q44 12 15 16Z M16 55 L16 84 Q46 71 16 55Z",
        L: "M0 8 Q18 6 21 1 Q10 41 21 82 Q37 84 47 65 Q56 106 2 98 C13 69 -2 28 0 8Z",
        S: "M48 30 C51 -7 4 -11 2 22 C0 57 40 54 32 78 Q23 97 14 66 Q-2 57 2 83 C15 116 53 98 47 66 C42 43 9 39 17 18 Q24 8 33 30 Q43 43 48 30Z",
        G: "M49 32 Q34 42 32 25 C24 -3 9 30 17 72 Q32 103 33 60 L24 64 L24 48 Q39 46 47 41 C42 60 59 95 34 99 C-6 108 -10 3 22 3 Q42 -4 49 32Z",
        A: "M0 99 Q9 29 22 5 Q26 -1 36 4 Q31 39 50 99 L34 96 L27 61 L17 62 L14 94Z M18 48 L27 46 L25 24Z"
    };
    const inscription = "THEINCREDIBLESTRINGBAND";
    // Left edge, cap line and lean, in the coordinates of the original sleeve.
    const layout = [
        [215,331,8], [251,382,3], [286,419,1],
        [316,425,5], [331,456,3], [354,461,2], [374,469,1], [394,479,0],
        [411,486,0], [430,496,0], [442,504,0], [461,511,0], [478,506,1],
        [503,484,0], [528,480,-2], [548,464,-1], [571,440,4], [585,459,2], [608,441,2],
        [635,433,-4], [657,408,4], [681,397,3], [707,386,5], [741,366,0]
    ];
    function title() {
        const word = new Path2D(), flourishes = new Path2D();
        word.fillType = "evenodd";
        for (const [i, letter] of [...inscription].entries()) {
            const [x0, top, lean] = layout[i];
            const w = layout[i + 1][0] - x0;
            const y0 = 539 - 26 * ((x0 - 480) / 270) ** 2;
            function bend(d: string) {
                return new Path2D(d.replace(/(-?\d+) (-?\d+)/g, (_, a, b) => {
                    const u = Number(a) / 50, v = Number(b) / 100;
                    const x = x0 + 1 + u * (w - 2) + (1 - v) * lean + (y0 - top) * .023 * sin(i * 3 + v * 8);
                    const y = top + (y0 - top) * v + (480 - x0) * (u - .5) * .115 * (1 - v);
                    return x + " " + y;
                }));
            }
            word.addPath(bend(letters[letter]));
            if (top < 490) {
                flourishes.addPath(bend("M-4 42 Q7 27 13 36 T27 43 Q39 48 51 24 M-3 78 C14 53 28 82 52 49 M-5 91 Q6 72 23 84 Q31 88 54 67 M-6 28 Q3 12 23 18 T51 8"));
            }
        }
        return {word, flourishes};
    }
    const {word, flourishes} = title();
    function printTitle() {
        // Curls climb both ends of the lettering like stems.
        const border = "M212 511 Q197 400 205 315 C216 290 209 356 222 372 Q243 389 237 408 C233 420 224 393 219 407 C210 436 248 415 235 451 Q217 474 229 487 Q247 501 217 517 M735 509 Q760 417 738 389 Q735 366 721 379 Q714 390 729 392 Q747 395 737 421";
        pen(border, iris, 14);
        pen(border, wine, 9);
        pen(border, lemon, 4);
        place(0, -5);
        paint(word, "#ab457e", 4.6, iris);
        ctx.restore();
        paint(word, null, 5.2, ink);
        paint(word, null, 4.1, wine);
        paint(word, lemon, 1.25, red);
        ctx.save();
        ctx.clip(word);
        paint(flourishes, null, 5, wine);
        paint(flourishes, null, 2, orange);
        ctx.translate(1, 1);
        paint(word, null, .9, gold);
        ctx.restore();
    }

    function oracle(t: number) {
        place(479, 487);
        const bands = [wine, pink, pearl, lemon, lime, blue, iris, plum];
        for (let i = 0; i < bands.length; i++) {
            const r = 43 - i * 2.5;
            ctx.beginPath();
            ctx.ellipse(0, 0, r + 12, r * .86, 0, PI, tau);
            ctx.fillStyle = bands[i];
            ctx.fill();
        }
        shape("M-40 0 Q0 -29 40 0 Q0 37 -40 0Z", lilac, 2);
        const open = 1 - .99 * Math.pow(.5 - .5 * cos(3 * t), 110);
        const aperture = new Path2D();
        aperture.moveTo(-32, 0);
        aperture.quadraticCurveTo(0, -25 * open, 32, 0);
        aperture.quadraticCurveTo(0, 31 * open, -32, 0);
        aperture.closePath();
        paint(aperture, pearl, 0);
        ctx.save();
        ctx.clip(aperture);
        place(6 * sin(t * 2), 0);
        oval(0, 0, 12, 13, mint, 1.2);
        for (let i = 0; i < 18; i++) {
            place(0, 0, tau * i / 18 + t);
            shape("M0 12 L-2 5 L2 5Z", [lemon, lime, pink, blue, pool, red][i % 6], .25);
            ctx.restore();
        }
        oval(0, 0, 5.5, 10.5, wine, .9);
        oval(0, 0, 2.5, 9.5, ink);
        oval(2, -5, 2, 2, pearl);
        ctx.restore();
        ctx.restore();
        paint(aperture, null, 1.7);
        ctx.restore();
    }


    // The sea and garden use the original sketch's 1000-unit square.
    function tide(t: number, margin: number) {
        const extent = Math.ceil((510 + margin) / 81);
        for (const dir of [-1, 1]) {
            place(502, 673, 0, dir, 1);
            for (let i = extent; i > 0; i--) {
                const a = i * 2.4 + 3 * t + dir;
                const y = 6 * sin(a) - Math.min(42, i * i * 1.15);
                const size = .41 + .095 * i + .17 * cos(i * 4 + dir);
                const flip = (i + dir) % 3 === 0;
                place(81 * i + 6 * cos(a), y, 0, flip ? -size : size, size * (1 + .11 * cos(a)));
                shape("M-113 66 C-35 42 -77 -28 -13 -40 C38 -52 56 1 24 15 C-11 30 -28 -3 -12 -13 C-37 -11 -22 40 14 29 Q66 8 103 29 Q50 27 16 54 C-33 86 -64 41 -113 66Z", iris, 2.7);
                shape("M-62 1 C-29 -83 51 -24 22 -2 C14 7 3 6 -5 1 Q13 1 11 -9 C7 -32 -37 -27 -62 1Z", i % 4 ? lemon : pink, 2, plum);
                shape("M-73 48 C-36 32 -60 8 -27 -10 C-36 12 -23 28 -3 35 Q-21 44 -42 32 L-40 42Z", i % 2 ? pearl : pool, 2.2);
                shape("M-50 13 C-37 -29 14 -33 15 -7 C16 8 -5 11 -6 -3 Q-4 3 3 -2 Q10 -9 0 -12 Q-24 -20 -50 13Z", violet, 1.8);
                shape("M-111 58 Q-69 45 -68 6 Q-55 37 -66 49 Q-45 47 -36 66 Q-72 49 -111 58Z", pool, 1.9, blue);
                pen("M-9 12 Q26 28 38 -7 M-51 49 Q-35 41 -24 48 Q0 56 26 41", violet, 4);
                shape("M-9 63 C30 66 64 12 95 39 Q68 31 43 65 Q53 64 69 57 Q47 85 -9 63Z", blue, 0);
                ctx.restore();
            }
            ctx.restore();
        }
        for (let i = 0; i < 13; i++) {
            oval(488 + 48 * sin(i * 1.6 + 2 * t), 667 + i * 3.2, 8 + 4 * sin(i), 3.2, pearl, 2);
        }
        for (let row = 0; row < 9; row++) {
            const offset = 36 * sin(t * 3 + row) - row % 2 * 90;
            for (let x = -180 * Math.ceil(margin / 180) - 180; x < 1200 + margin; x += 180) {
                place(x + offset, 703 + row * 17 + 7 * sin(x + t * 3));
                shape("M0 5 Q28 -9 79 -1 Q120 6 177 -7 Q156 9 118 7 L130 11 Q74 6 62 3 Q36 0 0 5Z",
                    [pool, blue, mint, azure, "#abe17e", azure, lime, iris, blue][row], 0);
                ctx.restore();
            }
        }
    }

    // One botanical unit. The veins follow the two halves of each curved leaf.
    function leaf(x: number, y: number, angle: number, size: number, color: string) {
        place(x, y, angle, size);
        shape("M0 0 C-34 -21 -7 -49 0 -79 C1 -57 34 -30 0 0Z", color, 1.4, jade);
        shape("M0 0 Q11 -24 0 -79 Q28 -34 0 0Z", grassGreen, 1.2, jade);
        pen("M0 -7 Q0 -42 0 -69 M0 -22 L-11 -37 M1 -32 L-8 -47 M1 -19 L11 -32", jade, 1.1);
        ctx.restore();
    }

    const flowers = [
        [red, gold, red, orange], [paper, shell, pink, gold],
        ["#eb7132", orange, gold, gold], [lemon, pink, red, wine]
    ];
    function bloom(kind: number, t: number) {
        const colors = flowers[kind], petals = [7, 9, 14, 6][kind];
        for (let row = 0; row < 2; row++) {
            place(0, 0, row * PI / petals + .09 * sin(t), row ? .67 : 1);
            for (let i = 0; i < petals; i++) {
                ctx.rotate(tau / petals);
                place(0, 0, 0, 8 / petals, 1 + .085 * sin(3 * i + t));
                shape("M0 -4 C-11 -11 -25 -32 -12 -39 Q-9 -46 0 -42 Q9 -47 13 -39 C25 -30 9 -9 0 -4Z", colors[row], 1.3, wine);
                shape("M0 -6 Q-9 -17 -11 -33 L-3 -24 L0 -38 L4 -22 L10 -30 Q11 -19 0 -6Z", colors[row + 1], 0);
                pen("M0 -8 L0 -27 M-3 -12 L-8 -25 M3 -12 L7 -22", wine, 1.3);
                ctx.restore();
            }
            ctx.restore();
        }
        oval(0, 0, 14, 14, colors[3], 2);
        for (let i = 0; i < 13; i++) {
            const a = i * 2.4, r = Math.sqrt(i) * 3;
            oval(r * cos(a), r * sin(a), 1.9, 1.9, kind % 2 ? wine : gold);
        }
    }

    // Each specimen has a different silhouette, growing from its own taproot.
    function plant(kind: number, t: number) {
        const a = t * 3 + kind;
        place(0, 856, .055 * sin(a));
        function stem(d: string, c = "#849751") {
            pen(d, ink, 6);
            pen(d, c, 3.7);
        }
        function flower(x: number, y: number, size: number, index: number) {
            place(x, y, .15 * sin(x + a), size);
            bloom(index, a);
            ctx.restore();
        }
        switch (kind) {
            case 0:
                stem("M0 0 Q33 -76 24 -137 M16 -52 L-32 -62 M13 -31 L35 -49");
                leaf(0, -6, -1.11, .83, grassGreen);
                leaf(10, -15, .95, .65, grassGreen);
                leaf(22, -86, -.68, .47, jade);
                shape("M24 -127 C-3 -148 33 -156 19 -169 Q51 -149 24 -127Z", red, 2);
                flower(-37, -67, .62, 1);
                flower(27, -96, .91, 1);
                flower(3, -28, .83, 1);
                break;
            case 1:
                stem("M0 0 L0 -117 M0 -54 L-43 -91 M1 -59 L48 -107 M0 -23 L-39 -45");
                for (let i = 0; i < 23; i++) {
                    const x = 43 * sin(i * 2.27), y = -29 - i * 4;
                    leaf(x, y, sin(i * 3.7) * 1.9, .45 + .22 * sin(i), i % 2 ? grassGreen : "#4d925b");
                }
                break;
            case 2:
                stem("M0 0 Q17 -49 -10 -95 Q20 -106 29 -89");
                leaf(-5, -32, -.21, 1.3, lime);
                leaf(0, -11, 1.35, 1, lime);
                flower(24, -88, .3, 2);
                flower(0, -39, 1, 2);
                break;
            case 3:
                stem("M0 0 Q-16 -57 17 -143 M0 -48 L-39 -105 M0 -17 L59 -107");
                for (let i = 0; i < 10; i++) leaf(0, -i * 10, i % 2 ? 1.25 : -1.25, .65, grassGreen);
                for (let i = 0; i < 11; i++) flower(36 * sin(i * 2.36), -29 - 10 * i, .37 + .085 * sin(i), 3);
                break;
            case 4:
                stem("M0 0 Q20 -110 9 -162", red);
                for (let i = 0; i < 11; i++) {
                    place(4, -12 - i * 10, i % 2 ? .59 : -.53, .9, .98 - i * .023);
                    shape("M0 0 C-32 -37 -7 -57 0 -99 Q0 -71 12 -55 C25 -28 0 -22 0 0Z", jade, 1.6);
                    shape("M0 0 Q-16 -27 0 -87 Q-4 -45 6 -41 Q7 -27 0 0Z", red, 1.2, wine);
                    ctx.restore();
                }
                for (let i = 0; i < 4; i++) flower(-12 + i * 15, -166 - 18 * sin(i), .28, 2);
                break;
            case 5:
                stem("M0 0 Q-9 -105 20 -115 M4 -91 L-16 -125");
                for (let i = 0; i < 6; i++) leaf(0, -10 - i * 12, i % 2 ? 1.21 : -1.3, .71, mint);
                flower(-16, -123, .39, 0);
                flower(24, -83, .59, 0);
                flower(-13, -31, .75, 0);
                break;
            case 6:
                stem("M0 0 Q-9 -92 6 -146");
                for (let i = 0; i < 8; i++) leaf(0, -16 - i * 13, i % 2 ? 1.33 : -1.3, .57, "#99c966");
                place(6, -140, .15 * cos(a));
                for (let i = -2; i < 3; i++) {
                    place(0, 0, i * .64);
                    shape("M0 0 Q-40 -42 2 -53 Q-6 -44 5 -34 Q16 -22 0 0Z", pearl, 2.6, wine);
                    pen("M0 0 Q-5 -24 -15 -32 M-4 -9 L4 -30", pink, 2.7);
                    ctx.restore();
                }
                ctx.restore();
        }
        ctx.restore();
    }

    function onion(t: number) {
        place(506, 856);
        for (const s of [-1, 1]) {
            place(0, 0, 0, s, 1);
            shape("M0 0 Q-8 -130 0 -209 Q9 -212 11 -205 Q6 -137 9 0Z", lime, 3);
            place(0, 0, .04 * sin(t * 3 + s));
            if (s > 0) {
                shape("M2 -9 Q11 -190 88 -199 Q22 -155 10 0Z", mint, 2.8);
                pen("M4 -13 Q26 -143 71 -186", jade, 3);
            }
            shape("M0 0 Q28 -119 76 -132 Q41 -88 4 0Z", lime, 3);
            pen("M13 -29 Q33 -95 63 -120", jade, 2.5);
            ctx.restore();
            ctx.restore();
        }
        ctx.scale(.77, .92);
        // Nest successively narrower skins around the two shoots.
        for (let i = 0; i < 10; i++) {
            place(0, 0, 0, 1 - i * .098, 1 - i * .032);
            shape("M0 -38 C-13 12 -84 19 -79 75 Q-74 123 0 114 Q65 126 78 79 C92 26 15 9 0 -38Z",
                [wine, pink, shell, pearl, pink, pink, pearl, shell, blush, pearl][i], 2.7, i ? wine : ink);
            ctx.restore();
        }
        ctx.restore();
    }

    // Lay out a strip of soil once. Group the stipples by ink to keep the
    // number of draw calls independent of the number of grains.
    const earth = [red, wine, "#501f38", "#b93417", gold, "#fb9652"].map(color => ({
        color, dots: new Path2D()
    }));
    let seed = 1967;
    function random() {
        seed = (1664525 * seed + 1013904223) >>> 0;
        return seed / 4294967296;
    }
    for (let i = 0; i < 3800; ++i) {
        const r = random() ** 3;
        const x = 500 * random(), y = random() * 200;
        earth[i % earth.length].dots.addOval(x, y, 1 + 10 * r, 1 + 7 * r);
    }
    // Each taproot forks into finer threads. Use the same positions as the
    // stems above ground, but let the roots wander independently below it.
    function roots() {
        const strands = [new Path2D(), new Path2D(), new Path2D()];
        function grow(x: number, y: number, drift: number, depth: number) {
            const p = strands[depth];
            let bend = 12 + random() * 27;
            p.moveTo(x, y);
            for (let i = 0; i < 4; i++) {
                const end = x + drift + (random() - .5) * 52;
                const h = (15 + random() * 12) * (1 + depth * .26);
                p.bezierCurveTo(x + bend, y + h * .45, end - bend, y + h * .55, end, y + h);
                y += h;
                x = end;
                bend = random() * 66 - 33;
                if (depth && i < 3) {
                    grow(x, y, (i ? -1 : 1) * (13 + random() * 16), depth - 1);
                    p.moveTo(x, y);
                }
            }
        }
        grow(0, 0, random() * 22 - 11, 2);
        return strands;
    }
    const gardenPlan = [104, 253, 379, 637, 737, 854, 958];
    const rootSystems = gardenPlan.map(roots);
    function soil(margin: number, bottom: number) {
        ctx.fillStyle = "#431635";
        ctx.fillRect(-margin, 845, 1000 + 2 * margin, bottom - 845);
        for (let y = 845; y < bottom; y += 200) {
            for (let x = -500 * Math.ceil(margin / 500); x < 1000 + margin; x += 500) {
                place(x, y);
                for (const {color, dots} of earth) paint(dots, color, 0);
                ctx.restore();
            }
        }
    }

    function grass(margin: number) {
        const count = Math.ceil((500 + margin) / 100);
        for (let i = -count; i <= count; i++) {
            const x = 500 + i * 100;
            // The grass conceals the joins between the stem and the roots.
            for (let j = 0; j < 5; j++) {
                place(x + j * 20, 851, .15 * sin(j + i), 1, .6 + .4 * cos(i * 3 + j));
                shape("M-17 0 Q-8 -2 -16 -22 Q-4 -21 0 -7 Q-4 -21 4 -33 Q11 -24 7 -10 Q13 -18 21 -18 Q10 -9 14 0Z", j % 2 ? lime : gold, 1.7);
                ctx.restore();
            }
        }
    }

    function bulbRoots() {
        for (let i = -6; i <= 6; i++) {
            place(500 + i * 4, 958, -.22 * i, .6);
            paint(rootSystems[(i + 6) % rootSystems.length][2], null, 4, shell);
            ctx.restore();
        }
    }

    function garden(t: number, margin: number, bottom: number) {
        soil(margin, bottom);
        const repeats = Math.ceil(margin / 1000);
        for (let i = -repeats; i <= repeats; i++) {
            for (const [j, x] of gardenPlan.entries()) {
                const px = x + 1000 * i;
                if (px < -margin - 120 || px > 1120 + margin) continue;
                place(px, 0);
                plant(j, t);
                ctx.translate(0, 847);
                const [tips, forks, trunk] = rootSystems[j];
                paint(tips, null, 2, j % 2 ? pink : gold);
                paint(forks, null, 7, ink);
                paint(forks, null, 4, mint);
                paint(trunk, null, 13, ink);
                paint(trunk, null, 10, j === 4 ? red : "#a8dbb8");
                paint(trunk, null, 4, paper);
                ctx.restore();
            }
        }
        grass(margin);
        bulbRoots();
        onion(t);
    }

    // Stationary grain and a faint diagonal screen, in device pixels.
    const stock = new RuntimeShader(`
        float noiseAt(float2 p) {
            float3 v = fract(p.xyx * float3(.1031, .1030, .0973));
            v += dot(v, v.yzx + 33.33);
            return fract((v.x + v.y) * v.z);
        }
        half4 main(float2 p) {
            float screen = sin(1.7*p.x + .7*p.y) * sin(1.7*p.y - .7*p.x);
            float n = noiseAt(floor(p)) + .35 * noiseAt(floor(p / float2(3,2))) - .675;
            half a = half(abs(n) * .163 + .029 + .02 * screen);
            return half4((n > 0. ? half3(1.,.91,.73) : half3(.15,.03,.19)) * a, a);
        }
    `);

    const duration = 16;
    let time = 0, last = 0, paused = false;
    let drag: { x: number, start: number } | undefined;
    window.addEventListener("keydown", e => {
        if (e.key === " " && !e.repeat) paused = !paused;
    });
    canvas.addEventListener("pointerdown", e => { drag = { x: e.clientX, start: time }; });
    canvas.addEventListener("pointermove", e => {
        if (drag) time = drag.start + (e.clientX - drag.x) * duration / canvas.width;
    });
    canvas.addEventListener("pointerup", () => { drag = undefined; });
    window.addEventListener("blur", () => { drag = undefined; });

    function draw(now: number) {
        if (!paused && !drag) time += (now - last) * .001 * speed.value;
        last = now;
        requestAnimationFrame(draw);
        const { width, height } = canvas;
        if (!width || !height) return;
        const t = tau * ((time / duration % 1 + 1) % 1);
        const scale = Math.min(width, height) / 1000;
        const margin = (width - Math.min(width, height)) / (2 * scale);
        const extra = (height - Math.min(width, height)) / (2 * scale);
        place(width / 2, height / 2, 0, scale);
        ctx.translate(-500, -500);
        ctx.lineJoin = "round";
        ctx.lineCap = "round";
        place(0, 0, 0, 1000 / 547);
        ctx.translate(-204, -176);
        sky(t, Math.max(margin, extra) * .547);
        wing(false, t);
        wing(true, t);
        figure(t);
        ctx.fillStyle = wash(519, 647, iris, pool, "#81d8dc", "#77b0ce", lime, iris);
        ctx.fillRect(204 - margin * .547, 523, 547 + 1.094 * margin, 140);
        oracle(t);
        printTitle();
        ctx.restore();
        tide(t, margin);
        garden(t, margin, 1000 + extra);
        ctx.restore();
        ctx.fillRectWithShader(stock, 0, 0, width, height);
    }
    requestAnimationFrame(draw);
}
