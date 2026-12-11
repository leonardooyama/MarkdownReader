// Renderiza as fórmulas LaTeX com o KaTeX.
//
// A md4c (com MD_FLAG_LATEXMATHSPANS) converte $...$ em <x-equation> e
// $$...$$ em <x-equation type="display">, com o TeX já escapado como texto.
// Aqui cada <x-equation> é trocado pelo resultado do KaTeX. Fórmulas com erro
// aparecem em vermelho (throwOnError: false) sem quebrar o resto da página.
(function () {
    'use strict';

    function renderAll() {
        if (typeof katex === 'undefined') {
            return;
        }
        var equations = document.querySelectorAll('x-equation');
        for (var i = 0; i < equations.length; ++i) {
            var el = equations[i];
            var display = el.getAttribute('type') === 'display';
            var host = document.createElement(display ? 'div' : 'span');
            host.className = display ? 'math math-display' : 'math math-inline';
            try {
                katex.render(el.textContent, host, {
                    displayMode: display,
                    throwOnError: false,
                    output: 'htmlAndMathml'
                });
            } catch (e) {
                host.textContent = el.textContent;
                host.className += ' math-error';
            }
            el.replaceWith(host);
        }
    }

    if (document.readyState === 'loading') {
        document.addEventListener('DOMContentLoaded', renderAll);
    } else {
        renderAll();
    }
})();
