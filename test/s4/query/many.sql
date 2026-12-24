-- 65531 names of 50 bytes. The view is temporary, as the view users is.
CREATE TEMP VIEW many AS WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM n WHERE i<65531) SELECT i,'n'||printf('%049d',i) AS name FROM n;
