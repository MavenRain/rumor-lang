-- The marks of the query fixtures, in the order of their replacement: a value
-- can contain a later mark. A fixture goes into the table source. The view
-- filled gives its text, and the table result refuses a mark that remains.
-- The hashes are those of texts that were written by hand.
.read test/s4/query/users.sql
.read test/s4/query/many.sql
CREATE TABLE marks(n INTEGER PRIMARY KEY,mark TEXT UNIQUE NOT NULL,value TEXT NOT NULL);
CREATE TABLE source(text TEXT NOT NULL);
CREATE TABLE result(text TEXT NOT NULL CHECK(text<>'' AND instr(text,'@')=0));
CREATE VIEW filled AS WITH RECURSIVE f(n,text) AS (SELECT 0,text FROM source UNION ALL SELECT marks.n,replace(f.text,mark,value) FROM f JOIN marks ON marks.n=f.n+1) SELECT rtrim(text,char(10)) AS text FROM f WHERE n=(SELECT max(n) FROM marks);

INSERT INTO marks(mark,value) VALUES
('@ok@','{"schema":"rumor-query-v1","ok":true,"form":"'),
('@no@','{"schema":"rumor-query-v1","ok":false,"form":"'),
('@none@','","rows":[],'),
('@end@',',"diagnostics":[]}'),
('@stay@','{"schema":"rumor-rename-v1","ok":false,"counts":{"renamed":0},');

CREATE TABLE faults(k TEXT,code TEXT,message TEXT,hint TEXT);
INSERT INTO faults VALUES
('MISSING','STORE_MISSING','there is no store','add a file first, or give the store with --db'),
('UNKNOWN','STORE_UNKNOWN','the store has no such item','write MODULE.NAME, or #HASH where a hash is permitted'),
('NAME','STORE_NAME','the new name is not a name or is a reserved word','use a name that a def can have'),
('CONFLICT','STORE_CONFLICT','the module has an item with the new name','choose a name that this module does not have'),
('LIMIT','QUERY_LIMIT','the answer is above the limit of a query','see the limits of a query in docs/STORE.md'),
('GRAPH','QUERY_TYPE','this query cannot read an item of this type','give an item of type Topology; see docs/STORE.md'),
('TOPIC','QUERY_TYPE','this query cannot read an item of this type','give an item of type Topic; see docs/STORE.md'),
('EITHER','QUERY_TYPE','this query cannot read an item of this type','give an item of type Topology or Topic; see docs/STORE.md'),
('INVALID','STORE_INVALID','the file is not a Rumor store or it is damaged','give the path of an intact rumor.db'),
('IO','IO','an earlier write to the store stopped in the middle','run add on this store once; keep the -journal file');
INSERT INTO marks(mark,value) SELECT '@'||k||'@','"diagnostics":[{"code":"'||code||'","def":"","line":0,"col":0,"message":"'||message||'","hint":"'||hint||'"}]}' FROM faults;
INSERT INTO marks(mark,value) SELECT '@'||k||'!@','langc: '||code||': 0:0: '||message||' ('||hint||')' FROM faults;
INSERT INTO marks(mark,value) SELECT '@usage!@',substr(text,1,instr(text,char(10))-1) FROM (SELECT CAST(readfile('test/s1/cli.expected') AS TEXT) AS text);

-- The rows of items. bare, second and pair are the item two with other names.
CREATE TABLE items(k TEXT,item TEXT,type TEXT,kind TEXT,names TEXT);
INSERT INTO items VALUES
('one','one','Bool','def','"graph.flow.also","graph.flow.one"'),
('two','two','Bool','def','"graph.flow.two"'),
('both','both','both','law','"graph.flow.both"'),
('far','far','Bool','def','"graph.flow.far"'),
('free','free','Type','def','"graph.flow.free"'),
('shape','shape','shape','def','"graph.flow.shape"'),
('bare','two','Bool','def',''),
('second','two','Bool','def','"graph.flow.second"'),
('pair','two','Bool','def','"graph.flow.second","graph.flow.two"'),
('pact','pact','Bool','contract','');
INSERT INTO marks(mark,value) SELECT '@'||k||'.row@','@'||k||'.open@}' FROM items;
INSERT INTO marks(mark,value) SELECT '@'||k||'.open@','{"hash":"@'||item||'@","type_hash":"@'||type||':t@","kind":"'||kind||'","names":['||names||']' FROM items;

-- The answers with 4096 rows: the users of free, and its history.
INSERT INTO marks(mark,value) SELECT '@users@',group_concat('{"hash":"'||hash||'","type_hash":"'||type_hash||'","kind":"def","names":[]}',',' ORDER BY hash) FROM users WHERE i<=4096;
INSERT INTO marks(mark,value) SELECT '@times@',group_concat('{"hash":"@free@"}',',') FROM users WHERE i<=4096;

-- The names that the store wide adds to the item far.
INSERT INTO marks(mark,value) SELECT '@many@',group_concat('"graph.flow.'||name||'"',',' ORDER BY i) FROM many;

CREATE TABLE hashes(k TEXT,hash TEXT CHECK(length(hash)=64));
INSERT INTO hashes VALUES
('one','eb3d4d2ae894f5f9f07aeeed62981f89595689a45cebc4cf8257c5c2252f4a23'),
('false','bfde50ee4fc274354e5d64636a3cd16c1517fe5997b29c99687adeabc27b0f35'),
('two','2f46fcdd130fd226e7b0b40bb38cce41055dffecaebde7b242ad93b86c3b9aa0'),
('both','ef600f3330579d80a6228eedaa5afdb7471674562089038357ba650c73b04092'),
('far','b37b7f159bf8efc6d6f5fefe74a2760d9612c744c071a82c51a713e3536865be'),
('free','8a21660f7cd1e367b943de50be9c90259cef81fcb2ca8dcf24dc6054b6f1c45a'),
('shape','33458f9f2b319aaead682001c06d9f593b5fd8a7d0f03ce4b648e39cf6878a24'),
('Bool:t','4080d5640d93a0cafa744cec497214b907f0438d5794f44c51ef03ab55e0c9f3'),
('Type:t','5c439b23834e407be655b84e5b0b01128df2f80e84d40fba020c2f0505a6efef'),
('both:t','7f2fa96c1b6c8c7b14ce13aec7ef56a37626654030ed96c05dd0ab435df31b7d'),
('shape:t','0ba8445ca95c2df2bb680cbb3e7eef4142d098a386038a450d304dc4cda34efb');
INSERT INTO hashes SELECT k,lower(hex(sha3('rumor-v1'||char(10)||text||char(10),256))) FROM (SELECT 'pact' AS k,'contract _ : Bool := true' AS text UNION ALL SELECT 'axiom','axiom _ : Bool := true');
INSERT INTO marks(mark,value) SELECT '@'||k||'@',hash FROM hashes;
INSERT INTO marks(mark,value) SELECT '@'||upper(k)||'@',upper(hash) FROM hashes WHERE k IN ('both','shape','Type:t');
INSERT INTO marks(mark,value) VALUES('@lf@','\n');
