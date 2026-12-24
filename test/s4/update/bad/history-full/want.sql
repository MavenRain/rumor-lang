-- A lower sequence number would leave the old hash last in the history.
INSERT INTO item(key,word,type,value) VALUES ('b1','def','Bool','true'),('b2','def','Bool','false');
INSERT INTO file VALUES(1,'b','b2');
INSERT INTO step VALUES('base','b','b1');
INSERT INTO verdict VALUES('STORE_INVALID','','','');
