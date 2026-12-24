-- All rows of the five tables, in the form of the view dump in tables.sql.
WITH m(module) AS (SELECT * FROM modules) SELECT 'module '||module FROM m ORDER BY module;
SELECT 'definition '||hash||' '||type_hash||' '||text FROM definitions ORDER BY hash;
SELECT 'dependency '||owner||' '||dep FROM dependencies ORDER BY owner,dep;
SELECT 'name '||module||'.'||name||' '||hash FROM names ORDER BY module||'.'||name;
SELECT 'history '||coalesce(module||'.'||name,'lost')||' '||history.hash
  FROM history LEFT JOIN names USING(id) ORDER BY module||'.'||name,seq;
