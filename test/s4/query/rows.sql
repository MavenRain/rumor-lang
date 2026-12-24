-- Bytes that must not go into an answer: a quote in a name, a tab in a text,
-- and upper-case digits in a type hash.
UPDATE names SET name='f"r' WHERE name='far';
UPDATE definitions SET text='def _ : Type := Bool'||char(9)||char(10) WHERE hash=(SELECT hash FROM names WHERE name='free');
UPDATE definitions SET type_hash=upper(type_hash) WHERE hash=(SELECT hash FROM names WHERE name='shape');
