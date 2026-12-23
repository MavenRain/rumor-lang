CREATE TABLE old AS SELECT * FROM names;
DROP TABLE names;
CREATE TABLE names(id INTEGER PRIMARY KEY,module TEXT NOT NULL REFERENCES modules(module), name TEXT NOT NULL,hash TEXT NOT NULL REFERENCES definitions(hash),UNIQUE(module,name));
INSERT INTO names SELECT * FROM old;
DROP TABLE old;
CREATE INDEX names_hash ON names(hash);
