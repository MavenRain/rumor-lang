-- At the limit each answer has 4096 rows. The last memory row is the total.
WITH RECURSIVE edges(i) AS (
    VALUES (0)
    UNION ALL
    SELECT i + 1 FROM edges WHERE i < 4095
),
ordered AS (SELECT i FROM edges ORDER BY i)
SELECT '{"schema":"rumor-query-v1","ok":true,"form":"frames","rows":[' ||
       group_concat('{"edge":' || i || ',"frame":1}') ||
       '],"diagnostics":[]}' FROM ordered
UNION ALL
SELECT '{"schema":"rumor-query-v1","ok":true,"form":"topology","rows":[' ||
       group_concat('{"edge":' || i || ',"from":0,"to":1,"link":"memory","frame":1,"queue":1}') ||
       '],"diagnostics":[]}' FROM ordered
UNION ALL
SELECT '{"schema":"rumor-query-v1","ok":true,"form":"memory","rows":[' ||
       group_concat('{"edge":' || i || ',"queues":2,"packets":1,"bytes_each":1}') ||
       ',{"total":"not known before S8"}],"diagnostics":[]}' FROM ordered WHERE i < 4095;
