-- The answers of three queries after the update of the case level and the
-- rename of caller.z to caller.fresh. The rename adds a row to the history.
CREATE TEMP TABLE want(n INTEGER, form TEXT, level INTEGER, key TEXT, name TEXT);
INSERT INTO want VALUES (1,'name',0,'z2','caller.fresh'),
 (2,'history',1,'z1',''),(2,'history',2,'z2',''),(2,'history',3,'z2',''),
 (3,'affected',1,'y2','base.y'),(3,'affected',1,'w2','caller.w'),(3,'affected',2,'z2','caller.fresh');
CREATE TEMP VIEW entry AS SELECT n, level, hash, CASE form WHEN 'history' THEN json_object('hash',hash)
    ELSE json_object('hash',hash,'type_hash',type_hash,'kind',word,'names',json_array(want.name)) END AS line
  FROM want JOIN made USING(key) JOIN item USING(key);
SELECT '{"schema":"rumor-query-v1","ok":true,"form":"'||form||'","rows":['||
    (SELECT group_concat(line,',') FROM (SELECT line FROM entry WHERE entry.n=f.n ORDER BY level,hash))||'],"diagnostics":[]}'
  FROM (SELECT DISTINCT n, form FROM want) f ORDER BY n;
