import fs from 'node:fs';
import path from 'node:path';
import { parseArgs } from 'node:util';
import { inspectorDll, projectDir } from '../Analysis/src/shared/paths.mjs';
import { captureSeason } from '../Analysis/src/authoring/season-snapshot.mjs';
import { compareSeasons, pairSources } from '../Analysis/src/authoring/season-diff.mjs';
import { json, requireFact, writeJson } from '../Analysis/src/authoring/prepared-inputs.mjs';

const usage = [
  'node Scripts/Compare-DORSeason.mjs capture <extracted-Content> <output-directory> [--inspector <dll>] [--dotnet <exe>] [--shipping-exe <exe>] [--label <build>]',
  'node Scripts/Compare-DORSeason.mjs compare <old/snapshot.json> <new/snapshot.json> <output-directory>'
].join('\n');

function createOutput(name) {
  const output = path.resolve(name);
  const fromProject = path.relative(projectDir, output).split(path.sep);
  const insideProject = fromProject[0] !== '..' && !path.isAbsolute(path.relative(projectDir, output));
  requireFact(!insideProject || (fromProject[0] === '.local' && fromProject.length > 1),
    'Use a new .local subdirectory for private output inside the checkout');
  requireFact(!fs.existsSync(output), 'Output directory already exists ' + output);
  fs.mkdirSync(output, { recursive: true });
  return output;
}

function summaryMarkdown(report) {
  const { summary, inventoryEvidence, provenance } = report;
  const oldExe = provenance.old.shippingExeSha256, newExe = provenance.new.shippingExeSha256;
  const exe = !oldExe || !newExe ? 'Shipping executable hashes unavailable for at least one snapshot.' :
    oldExe === newExe ? 'Shipping executable SHA256 matches.' : 'Shipping executable SHA256 changed.';
  const statuses = Object.entries(summary.rootStatuses);
  const changes = report.overclocks.filter(row => ['added', 'removed', 'changed'].includes(row.status));
  const formatRoot = row => {
    const name = row.nameZh ? row.nameZh + ' · ' : '';
    const displayed = row.after ?? row.before;
    return '- ' + row.status + ' · ' + name + '`' + displayed.objectPath + '`' +
      (row.overclockId ? ' · `' + row.overclockId + '`' : '');
  };
  return [
    '# Native overclock season comparison', '',
    (provenance.old.label ? 'Old build `' + provenance.old.label + '` · ' : 'Old snapshot · ') +
      summary.oldBankCount + ' banks · ' + summary.oldRootCount + ' root references',
    (provenance.new.label ? 'New build `' + provenance.new.label + '` · ' : 'New snapshot · ') +
      summary.newBankCount + ' banks · ' + summary.newRootCount + ' root references', '',
    ...statuses.map(([status, count]) => '- ' + status + ' · ' + count),
    '- Existing pairs requiring compatibility review · ' + summary.compatibilityReviewPairs,
    '- Existing pairs requiring evidence review · ' + summary.evidenceReviewPairs,
    '- Theoretical weapon-local pair candidates · ' + summary.theoreticalPairCandidates,
    '- Weapon owners without exactly one observed bank on both sides · ' + inventoryEvidence.ownersWithoutUniqueBankOnBothSides.length,
    '- Unresolved bank packages · old ' + inventoryEvidence.oldUnresolvedBanks.length + ' · new ' + inventoryEvidence.newUnresolvedBanks.length,
    '', exe, report.shippingLimit, '',
    ...(changes.length ? ['## Observed overclock changes', '', ...changes.map(formatRoot), ''] : []),
    'See [report.json](report.json) for field-level evidence and existing pair IDs.', ''
  ].join('\n');
}

async function main() {
  const { positionals, values } = parseArgs({
    allowPositionals: true,
    options: { inspector: { type: 'string' }, dotnet: { type: 'string' }, 'shipping-exe': { type: 'string' },
      label: { type: 'string' }, help: { type: 'boolean' } }
  });
  if (values.help || positionals.length === 0) {
    console.log(usage);
    return;
  }
  const [mode, ...args] = positionals;
  const readAuthoring = filename => json(path.join(projectDir, 'Authoring', filename));
  requireFact((mode === 'capture' && args.length === 2) ||
    (mode === 'compare' && args.length === 3 && Object.keys(values).length === 0), usage);
  const pairs = readAuthoring('stable-identities.json').pairs;
  const profile = readAuthoring('native-compatibility.json');
  const sources = pairSources(pairs, profile);
  if (mode === 'capture') {
    const [content, output] = args;
    const inspector = path.resolve(values.inspector ?? inspectorDll);
    requireFact(fs.statSync(inspector, { throwIfNoEntry: false })?.isFile(), 'Build UAssetInspector or supply --inspector ' + inspector);
    const directory = createOutput(output);
    const snapshot = await captureSeason({
      content: path.resolve(content), directory, dotnet: values.dotnet ?? 'dotnet', inspector,
      shippingExe: values['shipping-exe'], seeds: [...new Set([...sources.values()].flat())]
    });
    if (values.label) snapshot.provenance.label = values.label;
    const filename = path.join(directory, 'snapshot.json');
    writeJson(filename, snapshot);
    console.log('Captured ' + snapshot.banks.length + ' banks, ' + snapshot.roots.length + ' root references and ' +
      snapshot.packages.length + ' inspected packages in ' + filename);
    return;
  }
  const [old, next, output] = args;
  const report = compareSeasons(json(old), json(next), { identities: readAuthoring('overclock-identities.json').overclocks,
    profile, pairs, sources });
  const directory = createOutput(output);
  writeJson(path.join(directory, 'report.json'), report);
  fs.writeFileSync(path.join(directory, 'summary.md'), summaryMarkdown(report));
  console.log(path.join(directory, 'summary.md'));
}

main().catch(error => {
  console.error(error.message);
  process.exitCode = 1;
});
