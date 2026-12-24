-- One line for each name that is in only one of two lists: affected of the
-- first round, and the rows of query affected for the changed items. If one
-- item changed, the lists must have the same order too.
CREATE TEMP VIEW queried AS SELECT d.key AS item, r.key AS place, n.key AS at, n.value AS name FROM asked,
  json_each('['||replace(rtrim(reply,char(10)),char(10),',')||']') d, json_each(d.value,'$.rows') r, json_each(r.value,'$.names') n
  WHERE instr(skip,char(10)||n.value||char(10))=0;
CREATE TEMP VIEW moved AS SELECT a.key AS at, json_extract(a.value,'$.name') AS name
  FROM answer, json_each(doc,'$.affected') a WHERE round=1;
SELECT DISTINCT 'only in query: '||name FROM queried WHERE name NOT IN (SELECT name FROM moved);
SELECT 'only in update: '||name FROM moved WHERE name NOT IN (SELECT name FROM queried);
SELECT 'order: query '||coalesce(q,'nothing')||', update '||coalesce(u,'nothing') FROM
  (SELECT (SELECT group_concat(name,' ') FROM (SELECT name FROM queried ORDER BY item,place,at)) AS q,
    (SELECT group_concat(name,' ') FROM (SELECT name FROM moved ORDER BY at)) AS u)
  WHERE q IS NOT u AND (SELECT json_array_length(doc,'$.changed') FROM answer WHERE round=1)=1;
