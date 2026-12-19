/* HardBop Engine API reference — sidebar search. Dependency-free; the index is one JSON file
   fetched on the first keystroke, so ordinary page loads never pay for it. */
(function () {
	'use strict';

	var script = document.currentScript;
	if (!script) return;
	var root = script.src.replace(/assets\/search\.js.*$/, '');
	var input = document.getElementById('site-search');
	var panel = document.getElementById('search-results');
	if (!input || !panel) return;

	var index = null;
	var loading = false;
	var LIMIT = 12;

	function load() {
		if (index || loading) return;
		loading = true;
		fetch(root + 'assets/search-index.json')
			.then(function (response) { return response.json(); })
			.then(function (data) { index = data; render(input.value); })
			.catch(function () {
				panel.textContent = 'Search index failed to load.';
				panel.hidden = false;
			});
	}

	function matches(entry, tokens) {
		var haystack = (entry.t + ' ' + entry.k).toLowerCase();
		for (var i = 0; i < tokens.length; i++) {
			if (haystack.indexOf(tokens[i]) < 0) return -1;
		}
		var best = 2;
		for (var j = 0; j < tokens.length; j++) {
			var inTitle = entry.t.toLowerCase().indexOf(tokens[j]);
			var rank = inTitle < 0 ? 2 : (inTitle === 0 ? 0 : 1);
			if (rank < best) best = rank;
		}
		return best;
	}

	function render(query) {
		var tokens = query.toLowerCase().split(/\s+/).filter(Boolean);
		panel.textContent = '';
		if (!tokens.length) {
			panel.hidden = true;
			return;
		}
		if (!index) {
			panel.textContent = 'Loading the search index…';
			panel.hidden = false;
			return;
		}
		var hits = [];
		for (var i = 0; i < index.length && hits.length < LIMIT; i++) {
			var rank = matches(index[i], tokens);
			if (rank >= 0) hits.push({ rank: rank, entry: index[i] });
		}
		if (hits.length > 1) hits.sort(function (a, b) { return a.rank - b.rank; });
		if (!hits.length) {
			var empty = document.createElement('p');
			empty.className = 'search-empty';
			empty.textContent = 'No page matches “' + query + '”.';
			panel.appendChild(empty);
		}
		for (var h = 0; h < hits.length; h++) {
			var link = document.createElement('a');
			link.className = 'search-hit';
			link.href = root + hits[h].entry.p;
			var title = document.createElement('span');
			title.className = 'search-hit-title';
			title.textContent = hits[h].entry.t || hits[h].entry.p;
			var where = document.createElement('span');
			where.className = 'search-hit-path';
			where.textContent = hits[h].entry.s || hits[h].entry.p;
			link.appendChild(title);
			link.appendChild(where);
			panel.appendChild(link);
		}
		panel.hidden = false;
	}

	input.addEventListener('focus', load);
	input.addEventListener('input', function () { load(); render(input.value); });
	input.addEventListener('keydown', function (event) {
		if (event.key === 'Escape') {
			input.value = '';
			panel.hidden = true;
			input.blur();
		}
	});
	document.addEventListener('keydown', function (event) {
		if (event.key === '/' && !/^(INPUT|TEXTAREA)$/.test(document.activeElement.tagName)) {
			event.preventDefault();
			input.focus();
		}
	});
	document.addEventListener('click', function (event) {
		if (!panel.hidden && event.target !== input && !panel.contains(event.target)) {
			panel.hidden = true;
		}
	});
})();
