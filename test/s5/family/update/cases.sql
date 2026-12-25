-- The answer of update for each case, written by hand from docs/STORE.md:
-- ok, checked, reused, the names in affected, code, def, code of the checker.
-- The caller gives the table answer(name, j) with the JSON line of one case.
CREATE TABLE want(name TEXT PRIMARY KEY, line TEXT NOT NULL);
INSERT INTO want VALUES
('value','1|4|1|a.lu a.v|||'),
('chain','1|5|1|g.G g.H g.lt g.unused|||'),
('above','1|1|1|above.F|||'),
('both','1|7|1|a.lu a.v|||'),
('to-item','1|2|1|r.r|||'),
('to-family','1|2|0|r.r|||'),
('fewer','1|2|0|s.s|||'),
('more','1|2|0|s.s|||'),
('size','0|0|0||UPDATE_REFUSED|w.w|FINITE_INDEX'),
('law','0|0|0||UPDATE_REFUSED|lf.lf|PATH_BOUNDARY'),
('chain-law','0|0|0||UPDATE_REFUSED|lc.lc|PATH_BOUNDARY'),
('both-law','0|0|0||UPDATE_REFUSED|lf.lf|PATH_BOUNDARY'),
('args','0|0|0||UPDATE_REFUSED|a.v|FAMILY_ARGS'),
('item','0|0|0||UPDATE_REFUSED|a.v|NOT_FUNCTION'),
('sized','0|0|0||UPDATE_REFUSED|q.q|FAMILY_ARGS'),
('no-function','0|0|0||UPDATE_REFUSED|s.s|NOT_FUNCTION'),
('contract-law','0|0|0||CONTRACT_CHANGED|C|'),
('contract-def','0|0|0||CONTRACT_CHANGED|C|'),
('contract-below','0|0|0||CONTRACT_CHANGED|ck.ck|');
CREATE VIEW got AS SELECT name,
 json_extract(j,'$.ok')||'|'||json_extract(j,'$.checked')||'|'||json_extract(j,'$.reused')||'|'||
 ifnull((SELECT group_concat(n,' ') FROM (SELECT json_extract(value,'$.name') AS n FROM json_each(j,'$.affected') ORDER BY n)),'')||'|'||
 ifnull(json_extract(j,'$.diagnostics[0].code'),'')||'|'||
 ifnull(json_extract(j,'$.diagnostics[0].def'),'')||'|'||
 CASE WHEN json_extract(j,'$.diagnostics[0].code')='UPDATE_REFUSED'
 THEN replace(json_extract(j,'$.diagnostics[0].message'),'the checker refuses this definition with the new hashes: ','')
 ELSE '' END AS line
FROM answer;
-- A correct answer gives no row.
SELECT g.name||': want '||ifnull(w.line,'no row')||', got '||ifnull(g.line,'no answer')
FROM got g LEFT JOIN want w ON w.name=g.name WHERE w.line IS NOT g.line;
