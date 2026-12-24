-- The resolved texts of hash.rumor, written by hand, for the tables of
-- test/s4/update/tables.sql. The hashes come from sha3 of sqlite3, and never
-- from langc. A string is its source text, with the quotes and the escapes.
INSERT INTO item(key,word,type,value) VALUES
 ('one','def','Bytes 1','"a"'),
 ('escapes','def','Bytes 5','"\"\\\n\r\t"'),
 ('marks','def','Bytes 12','"one # -- one"');
-- The string has the text of a use of the first item, but it is not a use.
INSERT INTO item(key,word,type,value) SELECT 'named','def','Bytes 65','"#'||hash||'"' FROM made WHERE key='one';
INSERT INTO file VALUES(1,'one','one'),(3,'escapes','escapes'),(5,'marks','marks'),(7,'named','named');
