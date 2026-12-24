// Public playback IDs for the six approved audio-only comparison streams.
export const comparisonStreams = [
  {
    title: 'Choir × Vocals',
    description: 'The vocals’ changing brightness, the choir’s steadier level.',
    samples: [
      {key:'morph-demo-01-source-a',label:'Source A (Choir)',playbackId:'THdg01xkL01tLiTrxrwR3fsX7cpofNz008tNtSb7lZ00REQ',duration:30.063},
      {key:'morph-demo-01-source-b',label:'Source B (Vocals)',playbackId:'a200sqn1AN01sFde98ItowikfX5OXmJ00lR944xS39fsjI',duration:30.063},
      {key:'morph-demo-01-result',label:'Morph result',playbackId:'F202FgDggpFpML2EWV9hX01HgNLgUSQo7vint8z02Xv3Po',duration:30.072},
    ],
  },
  {
    title:'Cello × Lead',
    description: 'Follows the lead’s dips without dropping as far.',
    samples:[
      {key:'morph-demo-02-source-a',label:'Source A (Cello)',playbackId:'UoKgMEFf2w2wgLBEFLlt7tEG4y8DoKCqM2lBEZ01yNSM',duration:30.063},
      {key:'morph-demo-02-source-b',label:'Source B (Lead)',playbackId:'ZH5Bmv824B22OPpe61FwaEg00rf01gx9nG00GhqB8hk5Mc',duration:30.063},
      {key:'morph-demo-02-result',label:'Morph result',playbackId:'zcXdlDUWWAJZfacu802w7ymUifFzvsv02w3f9yIdNVcEs',duration:30.072},
    ],
  },
];
