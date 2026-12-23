/* Lightbox viewer for images and Mermaid diagrams.
 * Activated by right-clicking on an image or mermaid diagram.
 * Supports zoom in/out, scroll, drag-to-pan, and downloading the image.
 */
(function() {
    'use strict';

    var overlay, container, wrapper, toolbar, currentScale, isDragging, startX, startY, scrollLeftStart, scrollTopStart;
    var naturalW, naturalH;
    var current; // what Download saves: { kind: 'url' | 'svg', data, name }
    var MIN_SCALE = 0.1;
    var MAX_SCALE = 5.0;
    var SCALE_STEP = 0.25;
    /** Scale at which the current image exactly fits the window. */
    var fitScale = 1;
    var WHEEL_STEP = 0.1;

    function createOverlay() {
        if (overlay) return;

        overlay = document.createElement('div');
        overlay.className = 'lightbox-overlay';

        toolbar = document.createElement('div');
        toolbar.className = 'lightbox-toolbar';

        var zoomIn = document.createElement('button');
        zoomIn.innerHTML = '+';
        zoomIn.title = 'Zoom In';
        zoomIn.onclick = function(e) { e.stopPropagation(); zoom(SCALE_STEP); };

        var zoomOut = document.createElement('button');
        zoomOut.innerHTML = '\u2212'; // minus sign
        zoomOut.title = 'Zoom Out';
        zoomOut.onclick = function(e) { e.stopPropagation(); zoom(-SCALE_STEP); };

        var fitBtn = document.createElement('button');
        fitBtn.innerHTML = '\u2922'; // fit/reset icon
        fitBtn.title = 'Fit to Window';
        fitBtn.onclick = function(e) { e.stopPropagation(); fitToWindow(); };

        var downloadBtn = document.createElement('button');
        downloadBtn.innerHTML = '<svg width="16" height="16" viewBox="0 0 16 16" aria-hidden="true">'
            + '<path d="M8 1.5v8.2M4.4 6.4 8 10l3.6-3.6M2.5 13.5h11" fill="none" stroke="currentColor"'
            + ' stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round"/></svg>';
        downloadBtn.title = 'Download';
        downloadBtn.setAttribute('aria-label', 'Download');
        downloadBtn.onclick = function(e) { e.stopPropagation(); download(); };

        var closeBtn = document.createElement('button');
        closeBtn.innerHTML = '\u00d7'; // × close
        closeBtn.title = 'Close';
        closeBtn.onclick = function(e) { e.stopPropagation(); closeLightbox(); };

        toolbar.appendChild(zoomIn);
        toolbar.appendChild(zoomOut);
        toolbar.appendChild(fitBtn);
        toolbar.appendChild(downloadBtn);
        toolbar.appendChild(closeBtn);

        container = document.createElement('div');
        container.className = 'lightbox-container';

        wrapper = document.createElement('div');
        wrapper.className = 'lightbox-wrapper';
        container.appendChild(wrapper);

        overlay.appendChild(toolbar);
        overlay.appendChild(container);
        document.body.appendChild(overlay);

        // Close on click outside the content
        overlay.addEventListener('click', function(e) {
            if (e.target === overlay) closeLightbox();
        });

        // Close on Escape
        document.addEventListener('keydown', function(e) {
            if (e.key === 'Escape' && overlay.classList.contains('active')) {
                closeLightbox();
            }
        });

        // Mouse wheel zoom
        container.addEventListener('wheel', function(e) {
            e.preventDefault();
            var delta = e.deltaY < 0 ? WHEEL_STEP : -WHEEL_STEP;
            zoom(delta);
        }, { passive: false });

        // Drag to pan
        container.addEventListener('mousedown', function(e) {
            if (e.button !== 0) return;
            isDragging = true;
            startX = e.clientX;
            startY = e.clientY;
            scrollLeftStart = container.scrollLeft;
            scrollTopStart = container.scrollTop;
            container.classList.add('grabbing');
            e.preventDefault();
        });

        document.addEventListener('mousemove', function(e) {
            if (!isDragging) return;
            var dx = e.clientX - startX;
            var dy = e.clientY - startY;
            container.scrollLeft = scrollLeftStart - dx;
            container.scrollTop = scrollTopStart - dy;
        });

        document.addEventListener('mouseup', function() {
            if (isDragging) {
                isDragging = false;
                container.classList.remove('grabbing');
            }
        });
    }

    function zoom(delta) {
        // Limits and step size are relative to the fitted size, so a small image that was
        // enlarged to fill the window can still be zoomed in further, in useful steps.
        var base = Math.max(1, fitScale);
        var newScale = Math.max(MIN_SCALE, Math.min(MAX_SCALE * base, currentScale + delta * base));
        if (newScale === currentScale) return;

        // Remember scroll center before zoom
        var cx = (container.scrollLeft + container.clientWidth / 2) / (naturalW * currentScale);
        var cy = (container.scrollTop + container.clientHeight / 2) / (naturalH * currentScale);

        currentScale = newScale;
        applyScale();

        // Restore scroll center after zoom
        container.scrollLeft = cx * naturalW * currentScale - container.clientWidth / 2;
        container.scrollTop = cy * naturalH * currentScale - container.clientHeight / 2;
    }

    function applyScale() {
        var w = Math.round(naturalW * currentScale);
        var h = Math.round(naturalH * currentScale);
        wrapper.style.width = w + 'px';
        wrapper.style.height = h + 'px';
        wrapper.style.minWidth = w + 'px';
        wrapper.style.minHeight = h + 'px';
        var content = wrapper.querySelector('img, svg');
        if (content) {
            content.style.width = w + 'px';
            content.style.height = h + 'px';
        }
        // Center the wrapper when smaller than the container
        var cw = container.clientWidth;
        var ch = container.clientHeight;
        var padX = Math.max(0, (cw - w) / 2);
        var padY = Math.max(0, (ch - h) / 2);
        wrapper.style.marginLeft = padX + 'px';
        wrapper.style.marginRight = padX + 'px';
        wrapper.style.marginTop = padY + 'px';
        wrapper.style.marginBottom = padY + 'px';
    }

    function fitToWindow() {
        var vw = container.clientWidth;
        var vh = container.clientHeight;
        // Fill the window: shrink large images and enlarge small ones, keeping the aspect ratio
        fitScale = Math.min(vw / naturalW, vh / naturalH);
        if (!isFinite(fitScale) || fitScale <= 0) fitScale = 1;
        currentScale = fitScale;
        applyScale();
        // Center the content
        container.scrollLeft = (container.scrollWidth - container.clientWidth) / 2;
        container.scrollTop = (container.scrollHeight - container.clientHeight) / 2;
    }

    /** File name for an image: the last part of its address, or the alt text. */
    function fileName(src, alt) {
        if (!/^data:/i.test(src)) {
            var path = src.split(/[?#]/)[0];
            var last = path.substring(path.lastIndexOf('/') + 1);
            try { last = decodeURIComponent(last); } catch (e) { /* keep as is */ }
            if (last) return last;
        }
        return (alt || 'image').trim();
    }

    var SVG_NS = 'http://www.w3.org/2000/svg';
    var XML_NS = 'http://www.w3.org/XML/1998/namespace';

    /** Lines of text in an HTML label: <br> and block elements start a new line. */
    function labelLines(node) {
        var copy = node.cloneNode(true);
        copy.querySelectorAll('br').forEach(function(br) { br.replaceWith('\n'); });
        copy.querySelectorAll('p, div, li').forEach(function(el) { el.append('\n'); });
        return copy.textContent.split('\n')
            .map(function(l) { return l.replace(/\s+/g, ' ').trim(); })
            .filter(Boolean);
    }

    /**
     * Replaces HTML labels (<foreignObject>) with SVG text. Browsers show HTML inside an SVG,
     * but most other programs (macOS Preview, Quick Look, Inkscape, Illustrator) do not, and
     * the labels would be missing from the saved file.
     */
    function textLabels(svg) {
        svg.querySelectorAll('foreignObject').forEach(function(fo) {
            var lines = labelLines(fo);
            if (!lines.length) { fo.remove(); return; }
            var x = parseFloat(fo.getAttribute('x')) || 0;
            var y = parseFloat(fo.getAttribute('y')) || 0;
            var w = parseFloat(fo.getAttribute('width')) || 0;
            var h = parseFloat(fo.getAttribute('height')) || 0;
            var label = fo.querySelector('*');
            var style = label && label.isConnected ? getComputedStyle(label) : null;
            var text = document.createElementNS(SVG_NS, 'text');
            text.setAttribute('x', String(x + w / 2));
            text.setAttribute('y', String(y + h / 2));
            text.setAttribute('text-anchor', 'middle');
            text.setAttribute('dominant-baseline', 'central');
            if (style) {
                text.setAttribute('font-family', style.fontFamily);
                text.setAttribute('font-size', style.fontSize);
                text.setAttribute('fill', style.color);
            }
            lines.forEach(function(line, i) {
                var span = document.createElementNS(SVG_NS, 'tspan');
                span.setAttribute('x', String(x + w / 2));
                span.setAttribute('dy', i === 0 ? (-(lines.length - 1) * 0.6) + 'em' : '1.2em');
                span.textContent = line;
                text.appendChild(span);
            });
            fo.replaceWith(text);
        });
    }

    /** Standalone SVG file content for an SVG element, with HTML labels turned into SVG text. */
    function svgMarkup(svg) {
        var clone;
        if (svg.isConnected) {
            // Converted on a copy in the page, so the labels' fonts and colours can be read.
            clone = svg.cloneNode(true);
            clone.style.position = 'absolute';
            clone.style.left = '-10000px';
            document.body.appendChild(clone);
            textLabels(clone);
            clone.remove();
            clone.style.position = '';
            clone.style.left = '';
        } else {
            clone = svg.cloneNode(true);
            textLabels(clone);
        }
        clone.setAttribute('xmlns', SVG_NS);
        clone.setAttribute('xmlns:xlink', 'http://www.w3.org/1999/xlink');
        // Mermaid puts the space between words at the start of the next piece of text (" name").
        // Browsers keep it; other programs drop it unless whitespace is marked as significant.
        clone.setAttributeNS(XML_NS, 'xml:space', 'preserve');
        // Mermaid's mindmap stylesheet gives deep edges a negative stroke width. Browsers ignore
        // the invalid value and draw a 1px line; other programs may draw nothing.
        clone.querySelectorAll('style').forEach(function(st) {
            st.textContent = st.textContent.replace(/stroke-width:\s*-[\d.]+/g, 'stroke-width:1');
        });
        var vb = svg.getAttribute('viewBox');
        if (vb && !clone.getAttribute('width')) {
            var p = vb.split(/[\s,]+/);
            if (p.length === 4) {
                clone.setAttribute('width', p[2]);
                clone.setAttribute('height', p[3]);
            }
        }
        clone.style.maxWidth = '';
        if (!clone.getAttribute('style')) clone.removeAttribute('style');
        return '<?xml version="1.0" encoding="UTF-8"?>\n' + new XMLSerializer().serializeToString(clone);
    }

    /**
     * Standalone SVG file content for a Mermaid diagram. Mermaid draws the labels of many
     * diagram types as HTML; such a diagram is drawn again with SVG text labels from its source
     * (data-src). Diagrams without HTML labels are saved as shown, because drawing again could
     * change them (gitGraph makes up new commit IDs). Mindmaps are converted as shown, because
     * Mermaid does not centre their SVG text labels.
     *
     * @return {Promise<string>}
     */
    function diagramMarkup(svg) {
        var holder = svg.closest('.mermaid');
        var source = holder && holder.getAttribute('data-src');
        var mermaid = window.mermaid;
        if (!svg.querySelector('foreignObject')
                || /^mindmap$/i.test(svg.getAttribute('aria-roledescription') || '')
                || !source || !mermaid || !mermaid.render || !mermaid.mermaidAPI || !mermaid.mermaidAPI.getConfig) {
            return Promise.resolve(svgMarkup(svg));
        }
        var config = mermaid.mermaidAPI.getConfig();
        var restore = function() { mermaid.initialize(config); };
        mermaid.initialize(Object.assign({}, config, {
            startOnLoad: false,
            htmlLabels: false,
            flowchart: Object.assign({}, config.flowchart, { htmlLabels: false })
        }));
        return mermaid.render('lightbox-export-' + Date.now(), source).then(function(result) {
            restore();
            var drawn = new DOMParser().parseFromString(result.svg, 'image/svg+xml').documentElement;
            return drawn && drawn.nodeName === 'svg' ? svgMarkup(drawn) : svgMarkup(svg);
        }).catch(function() {
            restore();
            return svgMarkup(svg);
        });
    }

    /**
     * Saves what the lightbox shows. Inside the app the WebView cannot download, so this asks
     * the Java side (window.java in the preview, window.chatBridge in the AI chat), which shows
     * a Save dialog. In an ordinary browser (an exported HTML file) the browser downloads it.
     */
    function download() {
        if (!current) return;
        if (current.diagram) {
            var name = current.name;
            diagramMarkup(current.diagram).then(function(markup) {
                save({ kind: 'svg', data: markup, name: name });
            });
            return;
        }
        save(current);
    }

    function save(item) {
        var bridge = (window.java && window.java.saveImage) ? window.java
            : (window.chatBridge && window.chatBridge.saveImage) ? window.chatBridge : null;
        if (bridge) {
            bridge.saveImage(item.kind, item.data, item.name);
            return;
        }
        var a = document.createElement('a');
        var url = item.kind === 'svg'
            ? URL.createObjectURL(new Blob([item.data], { type: 'image/svg+xml' }))
            : item.data;
        a.href = url;
        a.download = item.name;
        a.rel = 'noopener';
        document.body.appendChild(a);
        a.click();
        a.remove();
        if (item.kind === 'svg') setTimeout(function() { URL.revokeObjectURL(url); }, 1000);
    }

    function openLightbox(element) {
        createOverlay();
        wrapper.innerHTML = '';
        currentScale = 1.0;
        current = null;

        if (element.tagName === 'IMG') {
            var img = document.createElement('img');
            img.src = element.src;
            img.alt = element.alt || '';
            wrapper.appendChild(img);
            current = { kind: 'url', data: element.src, name: fileName(element.src, element.alt) };

            var doFit = function() {
                naturalW = img.naturalWidth || img.width;
                naturalH = img.naturalHeight || img.height;
                // Delay fitToWindow to next frame so container has layout dimensions
                requestAnimationFrame(function() { fitToWindow(); });
            };

            overlay.classList.add('active');
            if (img.complete && img.naturalWidth > 0) {
                doFit();
            } else {
                img.onload = doFit;
            }
        } else if (element.tagName === 'svg' || (element.closest && element.closest('.mermaid'))) {
            var svg = element.tagName === 'svg' ? element : element.closest('.mermaid').querySelector('svg');
            if (!svg) return;
            var clone = svg.cloneNode(true);
            // Get the natural size from the SVG's rendered size in the document
            var rect = svg.getBoundingClientRect();
            naturalW = rect.width || 600;
            naturalH = rect.height || 400;
            // Also check viewBox for a better natural size
            var vb = svg.getAttribute('viewBox');
            if (vb) {
                var parts = vb.split(/[\s,]+/);
                if (parts.length === 4) {
                    naturalW = parseFloat(parts[2]) || naturalW;
                    naturalH = parseFloat(parts[3]) || naturalH;
                }
            }
            var label = svg.classList.contains('embedded-svg') && svg.getAttribute('aria-label');
            current = { diagram: svg,
                name: label ? label.trim().replace(/[\\/:*?"<>|]+/g, '_') + '.svg' : 'diagram.svg' };
            // Without a viewBox the copy can't scale to fit the window; build one from the
            // SVG's own width/height (or its size on the page)
            if (!clone.getAttribute('viewBox')) {
                var px = function(v) { return /^\s*[\d.]+(px)?\s*$/.test(v || '') ? parseFloat(v) : 0; };
                var w0 = px(svg.getAttribute('width')) || naturalW;
                var h0 = px(svg.getAttribute('height')) || naturalH;
                clone.setAttribute('viewBox', '0 0 ' + w0 + ' ' + h0);
                naturalW = w0;
                naturalH = h0;
            }
            clone.removeAttribute('style');
            clone.style.width = '100%';
            clone.style.height = '100%';
            wrapper.appendChild(clone);
            overlay.classList.add('active');
            // Delay to let layout settle
            setTimeout(function() { fitToWindow(); }, 50);
        }
    }

    function closeLightbox() {
        if (overlay) {
            overlay.classList.remove('active');
            wrapper.innerHTML = '';
        }
    }

    // Intercept right-click on images and mermaid diagrams
    document.addEventListener('contextmenu', function(e) {
        var target = e.target;

        // Check if right-clicking on an image (but not emoji)
        if (target.tagName === 'IMG' && !target.classList.contains('emoji')) {
            e.preventDefault();
            e.stopPropagation();
            openLightbox(target);
            return;
        }

        // Check if right-clicking on an SVG image that HTML export inlined as <svg class="embedded-svg">
        var embeddedSvg = target.closest && target.closest('svg.embedded-svg');
        if (embeddedSvg) {
            e.preventDefault();
            e.stopPropagation();
            openLightbox(embeddedSvg);
            return;
        }

                // Check if right-clicking on a mermaid SVG or element inside one
        var mermaidEl = target.closest('.mermaid');
        if (mermaidEl) {
            var svg = mermaidEl.querySelector('svg');
            if (svg) {
                e.preventDefault();
                e.stopPropagation();
                openLightbox(svg);
                return;
            }
        }

        // Check if right-clicking directly on an SVG inside a mermaid div
        if (target.tagName === 'svg' || target.closest('svg')) {
            var parentMermaid = (target.tagName === 'svg' ? target : target.closest('svg')).closest('.mermaid');
            if (parentMermaid) {
                e.preventDefault();
                e.stopPropagation();
                openLightbox(target.tagName === 'svg' ? target : target.closest('svg'));
                return;
            }
        }
    }, true); // Use capture phase to fire before other contextmenu handlers
})();
