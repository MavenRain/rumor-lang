-- The last sequence number is in use. Reading history still works.
UPDATE history SET seq=9223372036854775807 WHERE id=(SELECT id FROM names WHERE name='one');
