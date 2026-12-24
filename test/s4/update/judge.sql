-- One line for each field of an answer that is not the expected one. The
-- second round of an accepted update has empty lists. A refusal has empty
-- lists and zero counts, even if the last write of the transaction failed.
CREATE TEMP VIEW counts AS
  SELECT round, doc, CASE WHEN round=1 AND NOT EXISTS (SELECT 1 FROM verdict)
    THEN (SELECT count(*) FROM said WHERE kind='added') ELSE 0 END AS added,
    CASE WHEN NOT EXISTS (SELECT 1 FROM verdict) THEN (SELECT count(*) FROM file) ELSE 0 END AS items
  FROM answer;
CREATE TEMP VIEW field AS
  SELECT round, 'schema' AS field, 'rumor-update-v1' AS want, json_extract(doc,'$.schema') AS got FROM answer
  UNION ALL SELECT round, 'lines', 1, length(doc)-length(replace(doc,char(10),'')) FROM answer
  UNION ALL SELECT round, 'ok', (SELECT count(*)=0 FROM verdict), json_extract(doc,'$.ok') FROM answer
  UNION ALL SELECT round, 'diagnostics', (SELECT count(*) FROM verdict), json_array_length(doc,'$.diagnostics') FROM answer
  UNION ALL SELECT round, 'counts.added', added, json_extract(doc,'$.counts.added') FROM counts
  UNION ALL SELECT round, 'counts.known', items-added, json_extract(doc,'$.counts.known') FROM counts
  UNION ALL SELECT round, kind, CASE WHEN round=1 AND NOT EXISTS (SELECT 1 FROM verdict) THEN entries ELSE '[]' END,
    json_extract(doc,'$.'||kind) FROM answer JOIN list
  UNION ALL SELECT round, 'checked', 0, json_extract(doc,'$.checked') FROM answer JOIN verdict
  UNION ALL SELECT round, 'reused', 0, json_extract(doc,'$.reused') FROM answer JOIN verdict
  UNION ALL SELECT round, 'checked', checked, json_extract(doc,'$.checked') FROM answer JOIN counter USING(round)
  UNION ALL SELECT round, 'reused', reused, json_extract(doc,'$.reused') FROM answer JOIN counter USING(round) WHERE reused IS NOT NULL
  UNION ALL SELECT round, 'stderr', '', err FROM answer WHERE NOT EXISTS (SELECT 1 FROM verdict)
  UNION ALL SELECT round, 'stderr', 'langc: '||code||': ', substr(err,1,length(code)+9) FROM answer JOIN verdict
  UNION ALL SELECT round, 'code', code, json_extract(doc,'$.diagnostics[0].code') FROM answer JOIN verdict
  UNION ALL SELECT round, 'place', place, json_extract(doc,'$.diagnostics[0].line')||':'||json_extract(doc,'$.diagnostics[0].col')
    FROM answer JOIN verdict WHERE place<>''
  UNION ALL SELECT round, 'item', named, json_extract(doc,'$.diagnostics[0].def')
    FROM answer JOIN verdict WHERE named<>''
  UNION ALL SELECT round, 'checker', why, CASE WHEN instr(json_extract(doc,'$.diagnostics[0].message'),why)>0 THEN why END
    FROM answer JOIN verdict WHERE why<>''
  UNION ALL SELECT round, 'new fields', 0, (SELECT count(*) FROM json_each(doc,'$.diagnostics[0]')
    WHERE key NOT IN ('code','def','line','col','message','hint')) FROM answer JOIN verdict WHERE code='UPDATE_REFUSED';
SELECT 'round '||round||', '||field||': want '||want||', got '||coalesce(got,'nothing') FROM field WHERE got IS NOT want;
