WITH f(form) AS (VALUES ('hash'),('callers'),('dependents'),('affected')) SELECT form,json_extract(value,'$.names[0]') FROM f,json_each(CAST(readfile(form||'.json') AS TEXT),'$.rows') ORDER BY 1,2;
SELECT json_extract(CAST(readfile('type.json') AS TEXT),'$.rows[0].type_hash');
