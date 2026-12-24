-- The file gives a contract a new type. The position is that of the contract.
INSERT INTO item(key,word,type,value) VALUES
 ('b1','def','Bool','true'),('b2','def','Bool','false'),
 ('k1','contract','Path Bool true true','refl'),('k2','contract','Path Bool false false','refl');
INSERT INTO file VALUES(1,'b','b2'),(2,'k','k2');
INSERT INTO step VALUES('base','b','b1'),('base','k','k1');
INSERT INTO verdict VALUES('CONTRACT_CHANGED','2:1','','');
