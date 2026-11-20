"""Negative controls for proposal status and applied ADR lineage."""
import importlib.util
import pathlib
import unittest

spec=importlib.util.spec_from_file_location(
    'documentation_checker',pathlib.Path(__file__).with_name('verify-documentation.py'))
checker=importlib.util.module_from_spec(spec)
spec.loader.exec_module(checker)

INDEX='Docs/Architecture/Decisions/README.md'
OLD='Docs/Architecture/Decisions/0008-entity.md'
NEW='Docs/Architecture/Decisions/0027-components.md'


def documents(status='Proposed',index_status=None,old_status='Accepted'):
    return {
        INDEX:(
            '| [0008](0008-entity.md) | '+old_status+' | Entities |\n'
            '| [0027](0027-components.md) | '+(index_status or status)+' | Components |\n'),
        OLD:'- Status: '+old_status+'\n- Supersedes: none\n\n## Context\nOriginal decision.\n',
        NEW:'- Status: '+status+'\n- Supersedes: ADR-0008\n\n## Context\nNew decision.\n',
    }


class AdrStatusTests(unittest.TestCase):
    def test_proposal_is_indexed_without_applied_supersession(self):
        self.assertEqual(checker.audit_adr_index(documents()),[])

    def test_proposal_cannot_be_indexed_as_accepted(self):
        self.assertIn('ADR 0027: coverage/status mismatch',
                      checker.audit_adr_index(documents(index_status='Accepted')))

    def test_accepted_body_cannot_be_indexed_as_proposed(self):
        self.assertIn('ADR 0027: coverage/status mismatch',
                      checker.audit_adr_index(documents('Accepted','Proposed')))

    def test_accepted_successor_requires_predecessor_lineage(self):
        self.assertIn('ADR 0008: missing supersession 0027',
                      checker.audit_adr_index(documents('Accepted')))

    def test_accepted_successor_with_recorded_lineage_passes(self):
        docs=documents('Accepted')
        docs[INDEX]=docs[INDEX].replace('| Accepted | Entities',
                                      '| Accepted; partially superseded by 0027 | Entities')
        self.assertEqual(checker.audit_adr_index(docs),[])

    def test_missing_index_entry_reports_instead_of_crashing(self):
        docs=documents()
        docs[INDEX]='| [0027](0027-components.md) | Proposed | Components |\n'
        self.assertIn('ADR 0008: coverage/status mismatch',checker.audit_adr_index(docs))

    def test_duplicate_index_entry_rejects(self):
        docs=documents()
        docs[INDEX]+='| [0027](0027-components.md) | Proposed | Duplicate |\n'
        self.assertIn('ADR 0027: coverage/status mismatch',checker.audit_adr_index(docs))

    def test_invalid_status_rejects(self):
        self.assertIn('ADR 0027: coverage/status mismatch',
                      checker.audit_adr_index(documents('Draft')))

    def test_accepted_word_in_context_does_not_approve_proposal(self):
        docs=documents()
        docs[NEW]+='Accepted predecessors remain binding.\n'
        self.assertEqual(checker.adr_status(docs[NEW]),'Proposed')
        self.assertEqual(checker.audit_adr_index(docs),[])

    def test_wrong_index_target_rejects(self):
        docs=documents()
        docs[INDEX]=docs[INDEX].replace('(0027-components.md)','(0008-entity.md)')
        self.assertIn('ADR 0027: coverage/status mismatch',checker.audit_adr_index(docs))

    def test_ambiguous_metadata_status_rejects(self):
        docs=documents()
        docs[NEW]=docs[NEW].replace('## Context','- Status: Accepted\n\n## Context')
        self.assertIn('ADR 0027: coverage/status mismatch',checker.audit_adr_index(docs))

    def test_only_previously_proposed_adr_is_mutable(self):
        self.assertTrue(checker.mutable_adr_revision(NEW,documents()[NEW]))
        self.assertFalse(checker.mutable_adr_revision(OLD,documents()[OLD]))
        self.assertFalse(checker.mutable_adr_revision(NEW,documents('Accepted')[NEW]))

    def test_context_cannot_unfreeze_accepted_record(self):
        body=documents()[OLD]+'Proposed revisions are described elsewhere.\n'
        self.assertFalse(checker.mutable_adr_revision(OLD,body))

    def test_constitution_amendment_requires_strict_version_bump(self):
        old='| Scope | Owner | 2026-08-06 | `approve` |\n**Version**: 4.0.0\n'
        same='| Scope | Owner | 2026-08-06 | `approve` |\n**Version**: 4.0.0\n'
        self.assertFalse(checker.valid_constitution_amendment('.specify/memory/constitution.md',old,same))

    def test_constitution_amendment_must_preserve_historical_approval_rows(self):
        old='| Scope | Owner | 2026-08-06 | `approve` |\n**Version**: 4.0.0\n'
        dropped='| Scope | Owner | 2026-11-20 | accepted |\n**Version**: 5.0.0\n'
        self.assertFalse(checker.valid_constitution_amendment('.specify/memory/constitution.md',old,dropped))

    def test_constitution_amendment_with_version_bump_and_preserved_rows_passes(self):
        old='| Scope | Owner | 2026-08-06 | `approve` |\n**Version**: 4.0.0\n'
        bumped=old.replace('4.0.0','5.0.0')+'\n| New | Owner | 2026-11-20 | accepted |\n'
        self.assertTrue(checker.valid_constitution_amendment('.specify/memory/constitution.md',old,bumped))

    def test_accepted_proposal_remains_immutable(self):
        old='| Scope | Owner | 2026-10-31 | accepted |\n**Version**: 4.0.0\n'
        bumped=old.replace('4.0.0','5.0.0')
        self.assertFalse(checker.valid_constitution_amendment('.specify/memory/proposals/0001-cooked-content-byte-source.md',old,bumped))


if __name__=='__main__':
    unittest.main()
