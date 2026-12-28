"""Check the optional importer without network access or file writes."""
from unittest import TestCase, main
from unittest.mock import patch, mock_open
from pathlib import Path
import expand


class ImportTests(TestCase):
    @patch('expand.HTTPSConnection')
    def test_bad_codes_and_base_county_stay_offline(self, connection):
        for bad in ('18/4', '../1', '12345', '9999', '１８１４'):
            with self.assertRaises(ValueError):
                expand.install(bad)
        expand.install('1465')
        connection.assert_not_called()

    @patch('expand.HTTPSConnection')
    def test_reject_redirect_and_bad_lengths(self, connection):
        response = connection.return_value.getresponse.return_value.__enter__.return_value
        for status, size in [(302,'15'), (200,'0'), (200,'350000001')]:
            response.status=status
            response.getheader.return_value=size
            with self.assertRaises((ValueError,RuntimeError)):
                expand.download('1814',Path('raw'))
        response.read.assert_not_called()

    @patch('expand.HTTPSConnection')
    def test_response_body_and_incomplete_transfer(self, connection):
        response = connection.return_value.getresponse.return_value.__enter__.return_value
        response.status=200
        response.getheader.return_value='10'
        with patch.object(Path,'open',mock_open()) as stream:
            response.read.side_effect=[b'abcde',b'12345']
            expand.download('1814',Path('raw'))
            self.assertEqual(stream().write.call_count,2)
            response.read.side_effect=[b'abcde',b'']
            with self.assertRaisesRegex(ValueError,'5 of 10'):
                expand.download('1814',Path('raw'))


if __name__=='__main__':
    main()
